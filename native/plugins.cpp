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
#include <QFileDialog>
#include <QHeaderView>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QMessageBox>
#include <QMetaEnum>
#include <QPainter>
#include <QPluginLoader>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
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

QIcon statusLight(QColor color) {
    QPixmap dot(28, 28);
    dot.setDevicePixelRatio(2);
    dot.fill(Qt::transparent);
    QPainter painter(&dot);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(color.darker(125));
    painter.setBrush(color);
    painter.drawEllipse(QRectF(2, 2, 10, 10));
    painter.end();
    QIcon icon(dot);
    icon.addPixmap(dot, QIcon::Selected);
    return icon;
}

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
// Only a visible, direct child of a plugin root may be offered for uninstall.
QFileInfo installedFolder(const QList<QDir> &roots, const QString &id) {
    if (id.isEmpty() || id.startsWith('.') || QFileInfo(id).fileName() != id)
        return {};
    for (const auto &root : roots) {
        const QFileInfo entry(root, id);
        if (entry.isDir() || entry.isSymLink())
            return entry;
        if (entry.exists())
            break;
    }
    return {};
}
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
        return tr("Another plugin operation is in progress. Try again.");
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
            loader.setLoadHints({});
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

QString Plugins::setEnabled(const QString &id, bool enable) {
    const auto &root = roots.first();
    if (!root.mkpath("."))
        return tr("Cannot open %1").arg(root.absolutePath());
    QLockFile lock(root.filePath(".install.lock"));
    if (!lock.tryLock(0))
        return tr("Another plugin operation is in progress. Try again.");
    auto ids = enabledIds();
    ids.removeAll(id);
    if (enable) {
        const auto manifest = readManifest(roots, id);
        if (!manifest.error.isEmpty())
            return manifest.error;
        ids.append(id);
        ids.sort();
    }
    QSettings().setValue(enabledKey, ids);
    if (!bypass)
        apply(ids);
    return {};
}

QString Plugins::uninstall(const QFileInfo &package, const QString &id) {
    const auto &root = roots.first();
    if (!root.mkpath("."))
        return tr("Cannot open %1").arg(root.absolutePath());
    QLockFile lock(root.filePath(".install.lock"));
    if (!lock.tryLock(0))
        return tr("Another plugin operation is in progress. Try again.");
    if (package.filePath().isEmpty() || installedFolder(roots, id).filePath() != package.filePath())
        return tr("Plugin folder has changed. Refresh and try again.");

    // Detach the whole directory before deleting its contents. A failed rename
    // leaves the original installation intact and allows reactivation.
    QTemporaryDir removed(package.dir().filePath(".uninstall-XXXXXX"));
    if (!removed.isValid())
        return tr("Cannot create a temporary plugin folder.");
    auto ids = enabledIds();
    ids.removeAll(id);
    if (!bypass)
        apply(ids);
    bool detached;
    if (package.isJunction())
        detached = package.dir().rmdir(id);
    else if (package.isSymLink())
        detached = QFile::remove(package.filePath());
    else
        detached = package.dir().rename(id, removed.filePath("package"));
    if (!detached) {
        if (!bypass)
            apply(enabledIds());
        return tr("Cannot uninstall %1. Close other Fastmark windows and try again.").arg(id);
    }
    QSettings().setValue(enabledKey, ids);
    if (!removed.remove())
        return tr("Plugin uninstalled. Could not delete %1.").arg(removed.path());
    return {};
}

class PluginDialog final : public QDialog {
  public:
    explicit PluginDialog(Plugins &manager) : QDialog(&manager.editor), plugins(manager) {
        setWindowTitle(::tr("Manage Plugins"));
        setAcceptDrops(true);
        auto *layout = new QVBoxLayout(this);
        if (plugins.bypass) {
            auto *hint = new QLabel(::tr("Recovery mode. Enable and disable changes apply on the next normal start."));
            hint->setWordWrap(true);
            layout->addWidget(hint);
        }
        tabs = new QTabWidget;
        layout->addWidget(tabs);
        auto *installed = new QWidget;
        tabs->addTab(installed, ::tr("Installed"));
        auto *page = new QVBoxLayout(installed);
        auto *toolbar = new QHBoxLayout;
        auto *local = new QPushButton(::tr("Install from Folder…"));
        local->setToolTip(::tr("You can also drop plugin folders here."));
        toolbar->addWidget(local);
        toolbar->addStretch();
        auto *folder = new QPushButton(::tr("Open Plugin Folder"));
        toolbar->addWidget(folder);
        connect(folder, &QPushButton::clicked, this, [this] {
            const auto &root = plugins.roots.first();
            if (!root.mkpath(".") || !QDesktopServices::openUrl(QUrl::fromLocalFile(root.absolutePath())))
                status->setText(::tr("Cannot open %1").arg(root.absolutePath()));
        });
        auto *rescan = new QToolButton;
        rescan->setObjectName("refreshPlugins");
        rescan->setIcon(QIcon::fromTheme("view-refresh", style()->standardIcon(QStyle::SP_BrowserReload)));
        rescan->setToolTip(::tr("Refresh"));
        rescan->setAccessibleName(rescan->toolTip());
        toolbar->addWidget(rescan);
        connect(rescan, &QToolButton::clicked, this, [this] {
            status->clear();
            refresh(selectedId());
        });
        page->addLayout(toolbar);

        list = new QTreeWidget;
        list->setObjectName("installedPlugins");
        list->setHeaderLabels({::tr("Plugin"), ::tr("Status")});
        list->setRootIsDecorated(false);
        list->setItemsExpandable(false);
        list->setAlternatingRowColors(true);
        list->setAcceptDrops(false);
        list->viewport()->setAcceptDrops(false);
        list->header()->setStretchLastSection(false);
        list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        list->setAccessibleName(::tr("Installed"));
        page->addWidget(list, 1);
        empty = new QLabel(::tr("No plugins installed."));
        empty->setAlignment(Qt::AlignCenter);
        page->addWidget(empty, 1);
        detail = new QLabel;
        detail->setTextFormat(Qt::PlainText);
        detail->setWordWrap(true);
        page->addWidget(detail);
        auto *actions = new QHBoxLayout;
        toggle = new QPushButton;
        toggle->setObjectName("togglePlugin");
        uninstall = new QPushButton(::tr("Uninstall…"));
        uninstall->setObjectName("uninstallPlugin");
        actions->addWidget(toggle);
        actions->addWidget(uninstall);
        actions->addStretch();
        page->addLayout(actions);
        status = new QLabel;
        status->setObjectName("installStatus");
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        page->addWidget(status);
        tabs->addTab(createPluginCatalog(tabs, plugins.roots, [this](const QString &id) {
            status->clear();
            refresh(id);
        }), ::tr("Official Plugins"));

        connect(list, &QTreeWidget::currentItemChanged, this, [this] { updateActions(); });
        connect(local, &QPushButton::clicked, this, [this] {
            const auto path = QFileDialog::getExistingDirectory(this, ::tr("Install from Folder…"));
            if (!path.isEmpty())
                installFolders({QUrl::fromLocalFile(path)});
        });
        connect(toggle, &QPushButton::clicked, this, [this] {
            const auto id = selectedId();
            const bool enable = !list->currentItem()->data(0, Enabled).toBool();
            status->setText(plugins.setEnabled(id, enable));
            refresh(id);
        });
        connect(uninstall, &QPushButton::clicked, this, [this] { confirmUninstall(); });
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
        refresh({});
        resize(600, 400);
    }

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
            installFolders(event->mimeData()->urls());
        }
    }

  private:
    Plugins &plugins;
    QTabWidget *tabs;
    QTreeWidget *list;
    QPushButton *toggle, *uninstall;
    QLabel *empty, *detail, *status;
    enum Role { Id = Qt::UserRole, Enabled, Valid, Error };

    QString selectedId() const {
        return list->currentItem() ? list->currentItem()->data(0, Id).toString() : QString();
    }

    void updateActions() {
        const auto *item = list->currentItem();
        const bool enabled = item && item->data(0, Enabled).toBool();
        toggle->setText(enabled ? ::tr("Disable") : ::tr("Enable"));
        toggle->setEnabled(item && (enabled || item->data(0, Valid).toBool()));
        uninstall->setEnabled(!installedFolder(plugins.roots, selectedId()).filePath().isEmpty());
        detail->setText(item ? item->data(0, Error).toString() : QString());
        detail->setVisible(!detail->text().isEmpty());
    }

    void refresh(const QString &select) {
        const auto enabled = enabledIds();
        auto ids = enabled;
        for (const auto &root : plugins.roots)
            ids.append(root.entryList(QDir::Dirs | QDir::NoDotAndDotDot));
        ids.removeDuplicates();
        ids.sort(Qt::CaseInsensitive);
        const int previousRow = list->indexOfTopLevelItem(list->currentItem());
        list->clear();
        struct Status { QString text; QIcon light; };
        const Status running{::tr("Enabled"), statusLight(QColor(36, 150, 88))};
        const Status disabled{::tr("Disabled"), statusLight(QColor(125, 133, 143))};
        const Status failed{::tr("Error"), statusLight(QColor(210, 68, 68))};
        const Status pending{::tr("Enabled on next normal start"), statusLight(QColor(193, 135, 28))};
        const auto &enabledState = plugins.bypass ? pending : running;
        for (const auto &id : ids) {
            const auto manifest = readManifest(plugins.roots, id);
            const bool on = enabled.contains(id);
            const auto error = on && manifest.error.isEmpty() ? plugins.failures.value(id) : manifest.error;
            const auto &state = !error.isEmpty() ? failed : on ? enabledState : disabled;
            auto *item = new QTreeWidgetItem(list, {manifest.name.isEmpty() ? id : manifest.name, state.text});
            item->setIcon(1, state.light);
            item->setData(0, Id, id);
            item->setData(0, Valid, manifest.error.isEmpty());
            item->setData(0, Enabled, on);
            item->setData(0, Error, error);
            item->setToolTip(0, id.toHtmlEscaped());
            if (id == select)
                list->setCurrentItem(item);
        }
        if (!ids.isEmpty() && !list->currentItem())
            list->setCurrentItem(list->topLevelItem(qBound(0, previousRow, list->topLevelItemCount() - 1)));
        empty->setVisible(ids.isEmpty());
        list->setVisible(!ids.isEmpty());
        updateActions();
    }

    void confirmUninstall() {
        const auto id = selectedId();
        const auto package = installedFolder(plugins.roots, id);
        if (package.filePath().isEmpty()) {
            refresh(id);
            return;
        }
        const auto name = list->currentItem()->text(0);
        QMessageBox confirm(QMessageBox::Question, ::tr("Uninstall %1?").arg(name),
                            ::tr("Remove the installed plugin folder?") + "\n" +
                                QDir::toNativeSeparators(package.absoluteFilePath()),
                            QMessageBox::Cancel, this);
        confirm.setTextFormat(Qt::PlainText);
        auto *remove = confirm.addButton(::tr("Uninstall"), QMessageBox::DestructiveRole);
        confirm.setDefaultButton(QMessageBox::Cancel);
        confirm.exec();
        if (confirm.clickedButton() == remove) {
            const auto error = plugins.uninstall(package, id);
            status->setText(error.isEmpty() ? ::tr("Uninstalled %1").arg(name) : error);
            refresh(id);
        }
    }

    void installFolders(const QList<QUrl> &urls) {
        QStringList results;
        auto selected = selectedId();
        for (const auto &url : urls) {
            const auto path = url.toLocalFile();
            const auto id = QFileInfo(path).fileName();
            const auto error = installPluginFolder(plugins.roots, path);
            if (error.isEmpty())
                selected = id;
            results.append(error.isEmpty() ? ::tr("Installed %1").arg(id) : id + ": " + error);
        }
        tabs->setCurrentIndex(0);
        refresh(selected);
        status->setText(results.join('\n'));
    }
};

void Plugins::manage() {
    PluginDialog dialog(*this);
    dialog.exec();
}
