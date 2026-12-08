#include "plugins.h"
#include "plugincatalog.h"
#include "editor.h"
#include "preview.h"
#include <QApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QDropEvent>
#include <QLockFile>
#include <QMimeData>
#include <QTemporaryDir>
#include <QFile>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMetaEnum>
#include <QPluginLoader>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTranslator>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

bool validPluginId(const QString &id) {
    static const QRegularExpression pattern(QStringLiteral("\\A[a-z0-9][a-z0-9._-]{0,79}\\z"));
    return pattern.match(id).hasMatch();
}

bool pluginInstalled(const QList<QDir> &roots, const QString &id) {
    return std::any_of(roots.cbegin(), roots.cend(), [&](const QDir &root) {
        const QFileInfo path(root, id);
        return path.exists() || path.isSymLink();
    });
}

namespace {
constexpr auto enabledKey = "plugins/enabled";
QString tr(const char *s) { return QCoreApplication::translate("Plugins", s); }
QStringList enabledIds() {
    auto ids = QSettings().value(enabledKey).toStringList();
    ids.removeDuplicates();
    ids.sort();
    return ids;
}

QList<QDir> pluginRoots(const QString &directory) {
    if (!directory.isEmpty())
        return {QDir(directory)};
    const QDir appPlugins(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/plugins");
#ifdef Q_OS_LINUX
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    return {QDir(data.filePath("fastmark/plugins")), appPlugins};
#else
    return {appPlugins};
#endif
}

struct Manifest {
    QString name, library, translation, sourceFont, previewFont, split;
    QMap<QPalette::ColorRole, QColor> colors;
    QStringList fonts;
    QString error;
};

Manifest readManifest(const QList<QDir> &roots, const QString &id) {
    Manifest m;
    if (!validPluginId(id)) {
        m.error = tr("Invalid plugin folder name.");
        return m;
    }
    QDir dir(roots.first().filePath(id));
    for (const auto &root : roots) {
        const QFileInfo candidate(root, id);
        if (candidate.exists() || candidate.isSymLink()) {
            dir.setPath(candidate.filePath());
            break;
        }
    }
    QFile file(dir.filePath("plugin.json"));
    if (!QFileInfo(file).isFile()) {
        m.error = tr("Missing plugin.json. Choose an installable plugin folder.");
        return m;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        m.error = file.errorString();
        return m;
    }
    QJsonParseError parse;
    const auto json = QJsonDocument::fromJson(file.read(65537), &parse);
    const auto data = json.object();
    m.name = data.value("name").toString().trimmed();
    if (file.size() > 65536 || !json.isObject() || data.value("api").toDouble() != 1 ||
        m.name.isEmpty()) {
        m.error = parse.error == QJsonParseError::NoError ? tr("Expected a v1 plugin manifest with a name.")
                                                          : parse.errorString();
        return m;
    }
    for (const auto key : {"library", "translation", "sourceFont", "previewFont", "split"}) {
        if (data.contains(key) && (!data[key].isString() || data[key].toString().trimmed().isEmpty())) {
            m.error = tr("Invalid field: %1").arg(key);
            return m;
        }
    }
    auto localFile = [&](const QString &name) -> QString {
        if (name.isEmpty())
            return {};
        const QFileInfo info(dir, name);
        if (!info.isFile() || name != info.fileName() ||
            QFileInfo(info.canonicalFilePath()).absolutePath() != dir.canonicalPath()) {
            m.error = tr("Expected a file in the plugin folder: %1").arg(name);
            return {};
        }
        return info.canonicalFilePath();
    };
    m.library = localFile(data["library"].toString());
    m.translation = localFile(data["translation"].toString());
    if (data.contains("fonts") && !data["fonts"].isArray())
        m.error = tr("Invalid field: %1").arg("fonts");
    for (const auto &font : data["fonts"].toArray()) {
        if (font.toString().isEmpty()) {
            m.error = tr("Invalid field: %1").arg("fonts");
            break;
        }
        m.fonts.append(localFile(font.toString()));
    }
    m.sourceFont = data["sourceFont"].toString();
    m.previewFont = data["previewFont"].toString();
    m.split = data["split"].toString();
    if (!m.split.isEmpty() && m.split != "horizontal" && m.split != "vertical")
        m.error = tr("Invalid field: %1").arg("split");
    if (data.contains("palette") && !data["palette"].isObject())
        m.error = tr("Invalid field: %1").arg("palette");
    const auto colors = data["palette"].toObject();
    const auto roles = QMetaEnum::fromType<QPalette::ColorRole>();
    for (auto it = colors.begin(); it != colors.end(); ++it) {
        const auto role = roles.keyToValue(it.key().toLatin1().constData());
        const QColor color(it.value().toString());
        if (role < 0 || role >= QPalette::NColorRoles || role == QPalette::NoRole || !color.isValid()) {
            m.error = tr("Invalid palette color: %1").arg(it.key());
            break;
        }
        m.colors.insert(QPalette::ColorRole(role), color);
    }
    return m;
}
class PluginDialog final : public QDialog {
  public:
    using QDialog::QDialog;
    std::function<void(const QList<QUrl> &)> install;

  protected:
    void dragEnterEvent(QDragEnterEvent *event) override {
        const auto urls = event->mimeData()->urls();
        if (event->possibleActions().testFlag(Qt::CopyAction) && !urls.isEmpty() &&
            std::all_of(urls.cbegin(), urls.cend(), [](const QUrl &url) {
                return url.isLocalFile() && QFileInfo(url.toLocalFile()).isDir();
            })) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
        }
    }

    void dragMoveEvent(QDragMoveEvent *event) override {
        if (event->possibleActions().testFlag(Qt::CopyAction)) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
        }
    }

    void dropEvent(QDropEvent *event) override {
        if (event->possibleActions().testFlag(Qt::CopyAction)) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
            install(event->mimeData()->urls());
        }
    }
};
} // namespace

QString installPluginFolder(const QList<QDir> &roots, const QString &path) {
    const QFileInfo sourceInfo(QDir::cleanPath(path));
    const auto id = sourceInfo.fileName();
    const auto &root = roots.first();
    if (!validPluginId(id) || !sourceInfo.isDir() || sourceInfo.isSymLink())
        return tr("Invalid plugin folder name.");
    if (pluginInstalled(roots, id))
        return tr("Already installed: %1").arg(id);
    const auto sourceManifest = readManifest({sourceInfo.dir()}, id);
    if (!sourceManifest.error.isEmpty())
        return sourceManifest.error;
    if (!root.mkpath("."))
        return tr("Cannot open %1").arg(root.path());
    const QDir source(sourceInfo.canonicalFilePath());
    const auto relative = source.relativeFilePath(root.canonicalPath());
    if (relative == "." || (QDir::isRelativePath(relative) && relative != ".." && !relative.startsWith("../")))
        return tr("The plugin folder contains the installation directory.");

    QTemporaryDir staging(root.filePath(".install-XXXXXX"));
    QDir temp(staging.path());
    if (!staging.isValid() || !temp.mkdir(id))
        return tr("Cannot create a temporary plugin folder.");
    const QDir dest(temp.filePath(id));
    QDirIterator it(source.path(), QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const auto entry = it.fileInfo();
        const auto target = dest.filePath(source.relativeFilePath(entry.filePath()));
        if (entry.isSymLink() || entry.isJunction() ||
            !(entry.isDir() ? entry.isReadable() && dest.mkpath(target)
                            : entry.isFile() && QFile::copy(entry.filePath(), target)))
            return tr("Cannot copy plugin entry: %1").arg(entry.fileName());
    }
    return installStagedPlugin(roots, staging, id);
}

QString installStagedPlugin(const QList<QDir> &roots, const QTemporaryDir &staging, const QString &id) {
    if (!staging.isValid() || !validPluginId(id))
        return tr("Invalid plugin folder name.");
    QDir temp(staging.path());
    const auto &root = roots.first();
    const auto manifest = readManifest({temp}, id);
    if (!manifest.error.isEmpty())
        return manifest.error;
    if (!manifest.library.isEmpty() && QPluginLoader(manifest.library).metaData().value("IID").toString() != FastmarkPlugin_iid)
        return tr("Incompatible native plugin.");
    QLockFile lock(root.filePath(".install.lock"));
    if (!lock.tryLock(0))
        return tr("Another plugin installation is finishing. Try again.");
    if (pluginInstalled(roots, id))
        return tr("Already installed: %1").arg(id);
    if (!temp.rename(id, root.absoluteFilePath(id)))
        return tr("Cannot install %1").arg(id);
    auto enabled = enabledIds();
    if (enabled.removeAll(id))
        QSettings().setValue(enabledKey, enabled);
    return {};
}

struct Plugins::Package {
    Manifest manifest;
    QPluginLoader loader;
    QTranslator translator;
    std::unique_ptr<FastmarkExtension> extension;
    QList<int> fonts;

    ~Package() {
        extension.reset();
        for (int font : fonts)
            QFontDatabase::removeApplicationFont(font);
        if (loader.isLoaded())
            loader.unload();
    }

    QString load(const FastmarkContext &context) {
        if (!manifest.error.isEmpty())
            return manifest.error;
        if (!manifest.translation.isEmpty()) {
            if (!translator.load(manifest.translation))
                return tr("Cannot load translation catalog.");
            qApp->installTranslator(&translator);
        }
        for (const auto &file : manifest.fonts) {
            const int id = QFontDatabase::addApplicationFont(file);
            if (id < 0)
                return tr("Cannot load font: %1").arg(QFileInfo(file).fileName());
            fonts.append(id);
        }
        if (!manifest.library.isEmpty()) {
            loader.setFileName(manifest.library);
            if (loader.metaData().value("IID").toString() != FastmarkPlugin_iid)
                return tr("Incompatible native plugin.");
            auto *factory = qobject_cast<FastmarkPlugin *>(loader.instance());
            if (!factory)
                return loader.errorString();
            auto local = context;
            local.packageDirectory = QFileInfo(manifest.library).absolutePath();
            extension.reset(factory->activate(local));
            if (!extension)
                return tr("Plugin activation failed.");
        }
        return {};
    }
};

Plugins::Plugins(Editor &editor, QSplitter *splitter, FastmarkContext context, bool bypass, const QString &directory)
    : editor(editor), splitter(splitter), context(std::move(context)), sourceFont(editor.source->font()), bypass(bypass), roots(pluginRoots(directory)) {
    if (!bypass) {
        const auto ids = enabledIds();
        if (!ids.isEmpty())
            apply(ids);
    }
}

Plugins::~Plugins() {
    editor.preview->setRenderers({});
    active.clear();
}

void Plugins::restoreTranslations() {
    for (const auto &[id, package] : active) {
        if (!package->translator.isEmpty()) {
            qApp->removeTranslator(&package->translator);
            qApp->installTranslator(&package->translator);
        }
    }
}

void Plugins::apply(const QStringList &ids) {
    const bool hadFailures = !failures.isEmpty();
    failures.clear();
    QList<FastmarkExtension *> retainedRenderers;
    for (const auto &[id, package] : active) {
        if (ids.contains(id) && package->extension && package->extension->rendersBlocks())
            retainedRenderers.prepend(package->extension.get());
    }
    editor.preview->setRenderers(retainedRenderers);
    std::erase_if(active, [&](const auto &entry) { return !ids.contains(entry.first); });
    for (const auto &id : ids) {
        if (active.contains(id))
            continue;
        auto package = std::make_unique<Package>();
        package->manifest = readManifest(roots, id);
        const auto error = package->load(context);
        if (!error.isEmpty())
            failures.insert(id, error);
        else
            active.emplace(id, std::move(package));
    }

    QPalette palette;
    QString sourceFamily, previewFamily, split;
    QList<FastmarkExtension *> renderers;
    for (const auto &[id, package] : active) {
        const auto &m = package->manifest;
        for (auto it = m.colors.begin(); it != m.colors.end(); ++it)
            palette.setColor(it.key(), it.value());
        if (!m.sourceFont.isEmpty())
            sourceFamily = m.sourceFont;
        if (!m.previewFont.isEmpty())
            previewFamily = m.previewFont;
        if (!m.split.isEmpty())
            split = m.split;
        if (package->extension && package->extension->rendersBlocks())
            renderers.prepend(package->extension.get());
    }
    editor.preview->setRenderers(renderers);
    if (palette.resolveMask() != appliedPalette.resolveMask() || palette != appliedPalette) {
        editor.setPalette(palette);
        appliedPalette = palette;
    }
    if (sourceFamily != appliedSourceFont) {
        QFont font = sourceFont;
        if (!sourceFamily.isEmpty())
            font.setFamily(sourceFamily);
        editor.source->setFont(font);
        editor.source->setTabStopDistance(QFontMetricsF(font).horizontalAdvance(' ') * 4);
        appliedSourceFont = sourceFamily;
    }
    if (previewFamily != appliedPreviewFont) {
        QFont font;
        if (!previewFamily.isEmpty())
            font.setFamily(previewFamily);
        editor.preview->setFont(font);
        appliedPreviewFont = previewFamily;
    }
    if (split != appliedSplit) {
        splitter->setOrientation(split == "vertical" ? Qt::Vertical : Qt::Horizontal);
        appliedSplit = split;
    }
    restoreTranslations();
    if (!failures.isEmpty())
        editor.statusBar()->showMessage(tr("Some plugins could not load. Open Manage Plugins for details."));
    else if (hadFailures)
        editor.statusBar()->clearMessage();
}

void Plugins::manage() {
    PluginDialog dialog(&editor);
    dialog.setAcceptDrops(true);
    dialog.setWindowTitle(tr("Manage Plugins"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *hint = new QLabel(bypass ? tr("Recovery mode. Changes take effect on the next normal start.")
                                   : tr("Drop plugin folders here to install them. Native plugins run with your permissions."));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto *list = new QListWidget;
    list->setAcceptDrops(false);
    list->viewport()->setAcceptDrops(false);
    layout->addWidget(list);
    auto *status = new QLabel;
    status->setObjectName("installStatus");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->hide();
    layout->addWidget(status);
    const auto enabled = enabledIds();
    auto refresh = [&](QStringList checked) {
        list->clear();
        auto ids = enabled;
        for (const auto &root : roots)
            ids.append(root.entryList(QDir::Dirs | QDir::NoDotAndDotDot));
        ids.append(checked);
        ids.removeDuplicates();
        ids.sort();
        for (const auto &id : ids) {
            const auto manifest = readManifest(roots, id);
            const auto error = manifest.error.isEmpty() ? failures.value(id) : manifest.error;
            const auto title = manifest.name.isEmpty() ? id : QString("%1 (%2)").arg(manifest.name, id);
            auto *item = new QListWidgetItem(error.isEmpty() ? title : title + "\n" + error, list);
            item->setData(Qt::UserRole, id);
            item->setCheckState(checked.contains(id) ? Qt::Checked : Qt::Unchecked);
            if (!manifest.error.isEmpty() && !checked.contains(id))
                item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
        }
    };
    auto selection = [&] {
        QStringList ids;
        for (int i = 0; i < list->count(); ++i) {
            auto *item = list->item(i);
            if (item->checkState() == Qt::Checked)
                ids.append(item->data(Qt::UserRole).toString());
        }
        return ids;
    };
    dialog.install = [&](const QList<QUrl> &urls) {
        QStringList results;
        auto checked = selection();
        for (const auto &url : urls) {
            const auto path = url.toLocalFile();
            const auto error = installPluginFolder(roots, path);
            const auto id = QFileInfo(path).fileName();
            if (error.isEmpty())
                checked.removeAll(id);
            results.append(error.isEmpty() ? tr("Installed %1").arg(id) : id + ": " + error);
        }
        refresh(checked);
        status->setText(results.join('\n'));
        status->show();
    };
    refresh(enabled);
    auto *official = new QPushButton(tr("Official Plugins…"));
    official->setObjectName("officialPlugins");
    layout->addWidget(official);
    QObject::connect(official, &QPushButton::clicked, &dialog, [&] {
        auto checked = selection();
        for (const auto &id : browsePluginCatalog(&dialog, roots))
            checked.removeAll(id);
        refresh(checked);
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *folder = buttons->addButton(tr("Open Plugin Folder"), QDialogButtonBox::ActionRole);
    auto *rescan = buttons->addButton(tr("Refresh"), QDialogButtonBox::ActionRole);
    QObject::connect(folder, &QPushButton::clicked, &dialog, [&] {
        const auto &root = roots.first();
        if (!root.mkpath(".") || !QDesktopServices::openUrl(QUrl::fromLocalFile(root.absolutePath())))
            QMessageBox::warning(&dialog, dialog.windowTitle(), tr("Cannot open %1").arg(root.absolutePath()));
    });
    QObject::connect(rescan, &QPushButton::clicked, &dialog, [&] { refresh(selection()); });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(540, 320);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const auto ids = selection();
    QSettings().setValue(enabledKey, ids);
    if (!bypass && (ids != enabled || !failures.isEmpty())) {
        apply(ids);
        QStringList messages;
        for (auto it = failures.begin(); it != failures.end(); ++it)
            messages.append(it.key() + ": " + it.value());
        if (!messages.isEmpty())
            QMessageBox::warning(&editor, dialog.windowTitle(), messages.join('\n'));
    }
}
