#include "plugincatalog.h"
#include "language.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <functional>
#include <memory>

namespace {
QString tr(const char *s) { return QCoreApplication::translate("Plugins", s); }

const QUrl githubCatalog(QStringLiteral("https://raw.githubusercontent.com/itachi114514/fastmark/main/plugins/catalog.json"));

QUrl defaultCatalog() {
    // Cargo checkout builds can browse unpublished plugins and work offline.
    QDir dir(QCoreApplication::applicationDirPath());
    if ((dir.dirName() == "release" || dir.dirName() == "debug") && dir.cdUp() && dir.dirName() == "target" &&
        dir.cdUp() && dir.exists(".git") && dir.exists("plugins/catalog.json"))
        return QUrl::fromLocalFile(dir.filePath("plugins/catalog.json"));
    return githubCatalog;
}

struct Entry {
    QString id, name, description;
    QMap<QString, QByteArray> files;
};

// Catalog paths are relative to the package and portable across all supported platforms.
bool validFile(const QString &path) {
    static const QRegularExpression part(QStringLiteral(R"(\A[a-zA-Z0-9_][a-zA-Z0-9_.-]*\z)"));
    static const QRegularExpression device(QStringLiteral(R"(\A(con|prn|aux|nul|com[1-9]|lpt[1-9])(?:\.|\z))"),
                                           QRegularExpression::CaseInsensitiveOption);
    for (const auto &name : path.split('/')) {
        if (!part.match(name).hasMatch() || name.endsWith('.') || device.match(name).hasMatch())
            return false;
    }
    return true;
}

bool parseCatalog(const QByteArray &bytes, QList<Entry> &entries) {
    const auto catalog = QJsonDocument::fromJson(bytes).object();
    if (catalog.value("api").toDouble() != 1 || !catalog["plugins"].isArray())
        return false;
    static const QRegularExpression sha256(QStringLiteral(R"(\A[0-9a-f]{64}\z)"));
    QSet<QString> ids;
    for (const auto &value : catalog["plugins"].toArray()) {
        const auto obj = value.toObject();
        Entry entry{obj["id"].toString(), obj["name"].toString(), obj["description"].toString(), {}};
        if (fastmark_uses_chinese())
            entry.description = obj["description_zh_CN"].toString(entry.description);
        if (!validPluginId(entry.id) || !validFile(entry.id) || entry.name.trimmed().isEmpty() || ids.contains(entry.id))
            return false;
        ids.insert(entry.id);
        const auto files = obj["files"].toObject();
        if (!files.contains("plugin.json"))
            return false;
        for (auto it = files.begin(); it != files.end(); ++it) {
            const auto hash = it.value().toString();
            if (!validFile(it.key()) || !sha256.match(hash).hasMatch())
                return false;
            entry.files.insert(it.key(), QByteArray::fromHex(hash.toLatin1()));
        }
        entries.append(std::move(entry));
    }
    return true;
}

class CatalogDialog final : public QDialog {
  public:
    CatalogDialog(QWidget *parent, const QList<QDir> &roots, const QUrl &url)
        : QDialog(parent), roots(roots), catalog(url) {
        setWindowTitle(::tr("Official Plugins"));
        setObjectName("pluginCatalog");
        auto *layout = new QVBoxLayout(this);
        location = new QLabel;
        location->setTextFormat(Qt::PlainText);
        location->setWordWrap(true);
        auto *sources = new QHBoxLayout;
        sources->addWidget(location, 1);
        github = new QPushButton("GitHub");
        local = new QPushButton(::tr("Local Checkout…"));
        sources->addWidget(github);
        sources->addWidget(local);
        layout->addLayout(sources);
        list = new QListWidget;
        list->setObjectName("catalogList");
        layout->addWidget(list);
        status = new QLabel;
        status->setObjectName("catalogStatus");
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        layout->addWidget(status);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
        install = buttons->addButton(::tr("Install"), QDialogButtonBox::ActionRole);
        install->setObjectName("catalogInstall");
        retry = buttons->addButton(::tr("Refresh"), QDialogButtonBox::ActionRole);

        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(list, &QListWidget::currentRowChanged, this, [this] { updateInstall(); });
        connect(install, &QPushButton::clicked, this, [this] { startInstall(); });
        connect(retry, &QPushButton::clicked, this, [this] { loadCatalog(); });
        connect(github, &QPushButton::clicked, this, [this] {
            catalog = githubCatalog;
            loadCatalog();
        });
        connect(local, &QPushButton::clicked, this, [this] {
            const auto root = QFileDialog::getExistingDirectory(this, ::tr("Choose the Fastmark checkout or its plugins folder"));
            if (root.isEmpty())
                return;
            const QDir dir(root);
            catalog = QUrl::fromLocalFile(dir.filePath(dir.exists("catalog.json") ? "catalog.json" : "plugins/catalog.json"));
            loadCatalog();
        });
        resize(580, 350);
        loadCatalog();
    }

    ~CatalogDialog() override {
        if (current) {
            current->disconnect(this);
            current->abort();
            delete current;
        }
    }

    QStringList installed;

  private:
    const QList<QDir> &roots;
    QUrl catalog;
    QNetworkAccessManager network;
    QNetworkReply *current = nullptr;
    QList<Entry> entries;
    QPushButton *install, *local, *retry, *github;
    QLabel *location, *status;
    QListWidget *list;
    std::unique_ptr<QTemporaryDir> staging;
    QStringList pending;

    void updateInstall() {
        const int row = list->currentRow();
        install->setEnabled(!staging && row >= 0 && row < entries.size() && !pluginInstalled(roots, entries[row].id));
    }

    void finishInstall(const QString &message) {
        staging.reset();
        pending.clear();
        status->setText(message);
        list->setEnabled(true);
        local->setEnabled(true);
        github->setEnabled(true);
        retry->setEnabled(true);
        updateInstall();
    }

    void fetch(const QUrl &url, const std::shared_ptr<QIODevice> &out, qint64 limit, std::function<void()> done,
               std::shared_ptr<QCryptographicHash> hash = {}) {
        QNetworkRequest request(url);
        request.setTransferTimeout(30000);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
        auto *reply = network.get(request);
        current = reply;
        reply->setReadBufferSize(128 * 1024);
        auto drain = [reply, out, limit, hash] {
            while (reply->bytesAvailable() > 0) {
                const auto bytes = reply->read(128 * 1024);
                if (bytes.isEmpty() || (limit && out->pos() + bytes.size() > limit) || out->write(bytes) != bytes.size())
                    return false;
                if (hash)
                    hash->addData(bytes);
            }
            return true;
        };
        connect(reply, &QIODevice::readyRead, this, [reply, drain] {
            if (!drain()) {
                reply->setProperty("writeFailed", true);
                reply->abort();
            }
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, out, drain, done = std::move(done)] {
            current = nullptr;
            reply->deleteLater();
            const bool failedWrite = reply->property("writeFailed").toBool() || !drain();
            if (failedWrite || reply->error() != QNetworkReply::NoError) {
                out->close();
                finishInstall(failedWrite ? ::tr("Could not store the downloaded file.") : reply->errorString());
                return;
            }
            done();
        });
    }

    void loadCatalog() {
        if (current) {
            current->disconnect(this);
            current->abort();
            current->deleteLater();
            current = nullptr;
        }
        github->setVisible(catalog.isLocalFile());
        entries.clear();
        list->clear();
        updateInstall();
        location->setText(catalog.isLocalFile() ? QDir::toNativeSeparators(catalog.toLocalFile())
                                                : QStringLiteral("GitHub · itachi114514/fastmark · plugins"));
        status->setText(::tr("Loading plugin catalog…"));
        auto buffer = std::make_shared<QBuffer>();
        buffer->open(QIODevice::WriteOnly);
        fetch(catalog, buffer, 1024 * 1024, [this, buffer] {
            QList<Entry> parsed;
            if (!parseCatalog(buffer->data(), parsed)) {
                finishInstall(::tr("Invalid plugin catalog."));
                return;
            }
            entries = std::move(parsed);
            for (const auto &entry : entries) {
                const auto label = pluginInstalled(roots, entry.id) ? ::tr("%1 (installed)").arg(entry.name) : entry.name;
                list->addItem(label + "\n" + entry.description);
            }
            if (!entries.isEmpty())
                list->setCurrentRow(0);
            status->setText(entries.isEmpty() ? ::tr("No plugins in this catalog.") : QString());
        });
    }

    void startInstall() {
        const int row = list->currentRow();
        if (row < 0 || staging)
            return;
        const auto &root = roots.first();
        if (!root.mkpath(".")) {
            finishInstall(::tr("Cannot open %1").arg(root.path()));
            return;
        }
        staging = std::make_unique<QTemporaryDir>(root.filePath(".install-XXXXXX"));
        const auto &entry = entries[row];
        if (!staging->isValid() || !QDir(staging->path()).mkdir(entry.id)) {
            finishInstall(::tr("Cannot create a temporary plugin folder."));
            return;
        }
        pending = entry.files.keys();
        list->setEnabled(false);
        install->setEnabled(false);
        local->setEnabled(false);
        github->setEnabled(false);
        retry->setEnabled(false);
        downloadNext();
    }

    void downloadNext() {
        const auto &entry = entries[list->currentRow()];
        const QDir dir(staging->filePath(entry.id));
        if (pending.isEmpty()) {
            const auto error = installStagedPlugin(roots, *staging, entry.id);
            if (error.isEmpty()) {
                installed.append(entry.id);
                list->currentItem()->setText(::tr("%1 (installed)").arg(entry.name) + "\n" + entry.description);
            }
            finishInstall(error.isEmpty() ? ::tr("Installed %1").arg(entry.name) : error);
            return;
        }
        const auto path = pending.takeFirst();
        status->setText(::tr("Downloading %1").arg(entry.id + "/" + path));
        const auto url = catalog.resolved(QUrl(entry.id + "/" + path));
        const QFileInfo target(dir, path);
        auto file = std::make_shared<QFile>(target.filePath());
        if (!target.dir().mkpath(".") || !file->open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            finishInstall(::tr("Cannot create %1").arg(path));
            return;
        }
        auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
        fetch(url, file, 0, [this, file, hash, path, expected = entry.files.value(path)] {
            const bool verified = file->flush() && hash->result() == expected;
            file->close();
            if (!verified) {
                finishInstall(::tr("File verification failed: %1").arg(path));
                return;
            }
            downloadNext();
        }, hash);
    }
};
} // namespace

QStringList browsePluginCatalog(QWidget *parent, const QList<QDir> &roots, const QUrl &catalog) {
    CatalogDialog dialog(parent, roots, catalog.isEmpty() ? defaultCatalog() : catalog);
    dialog.exec();
    return dialog.installed;
}
