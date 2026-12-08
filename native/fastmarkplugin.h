// Fastmark's public Qt 6 plugin API. Build plugins independently of Fastmark.
#pragma once
#include <QtPlugin>
#include <QFont>
#include <QPalette>
#include <QString>
#include <functional>

class QMainWindow;
class QMenu;
class QPlainTextEdit;
class QTextCursor;

struct FastmarkContext {
    QMainWindow *window;
    QPlainTextEdit *source;
    QMenu *menu;
    QString packageDirectory;
    std::function<QString()> documentPath;
    std::function<QString()> documentText;
    std::function<void(const QString &)> openDocument;
    std::function<bool()> saveDocument;
    std::function<void()> refreshPreview;
};

struct FastmarkBlockContext {
    QFont font;
    QPalette palette;
    QString directory;
    int width;
    qreal pixelRatio;
    bool textOnly;
};

// One instance per enabled plugin and window. Release all contributions on destruction.
class FastmarkExtension {
  public:
    virtual ~FastmarkExtension() = default;
    virtual bool rendersBlocks() const { return false; }
    virtual bool acceptsBlock(QStringView) const { return false; }
    virtual void renderBlock(QStringView, QTextCursor &, const FastmarkBlockContext &) {}
};

class FastmarkPlugin {
  public:
    virtual ~FastmarkPlugin() = default;
    // Copy the context if needed after this call. The host owns the returned instance.
    virtual FastmarkExtension *activate(const FastmarkContext &context) = 0;
};

#define FastmarkPlugin_iid "org.fastmark.Plugin/1.0"
Q_DECLARE_INTERFACE(FastmarkPlugin, FastmarkPlugin_iid)
