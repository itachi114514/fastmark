#include "fastmarkplugin.h"
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QMenu>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QTextCursor>

class Tools final : public QObject, public FastmarkExtension {
  public:
    explicit Tools(const FastmarkContext &context) {
        auto add = [&](const QString &name, const QString &label, auto callback) {
            auto *action = new QAction(label, this);
            action->setObjectName(name);
            connect(action, &QAction::triggered, this, callback);
            context.menu->addAction(action);
        };
        add("copyMarkdown", tr("Copy Document as Markdown"), [read = context.documentText] {
            auto *mime = new QMimeData;
            const auto text = read();
            mime->setData("text/markdown", text.toUtf8());
            mime->setText(text);
            QApplication::clipboard()->setMimeData(mime);
        });
        add("pasteMarkdown", tr("Insert Markdown from Clipboard"), [source = context.source] {
            const auto *mime = QApplication::clipboard()->mimeData();
            if (mime && (mime->hasFormat("text/markdown") || mime->hasText())) {
                const auto text = mime->hasFormat("text/markdown")
                                      ? QString::fromUtf8(mime->data("text/markdown")) : mime->text();
                auto cursor = source->textCursor();
                cursor.beginEditBlock();
                cursor.insertText(text);
                cursor.endEditBlock();
                source->setTextCursor(cursor);
            }
        });
    }
    bool rendersBlocks() const override { return true; }
    bool acceptsBlock(QStringView raw) const override { return raw.startsWith(u"!! "); }
    void renderBlock(QStringView raw, QTextCursor &out, const FastmarkBlockContext &style) override {
        QTextCharFormat emphasis;
        emphasis.setForeground(style.palette.link());
        emphasis.setFontWeight(QFont::Bold);
        out.insertText(QStringLiteral("!  "), emphasis);
        out.insertText(raw.sliced(3).trimmed().toString(), QTextCharFormat());
    }
};

class MarkdownTools final : public QObject, public FastmarkPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID FastmarkPlugin_iid)
    Q_INTERFACES(FastmarkPlugin)
  public:
    FastmarkExtension *activate(const FastmarkContext &context) override { return new Tools(context); }
};

#include "tools.moc"
