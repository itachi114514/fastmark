#pragma once
#include "core.h"
#include <KMainWindow>
#include <KSyntaxHighlighting/Repository>
#include <QPlainTextEdit>
#include <QPointer>
#include <memory>
#include <utility>
class QActionGroup;
class KToolBar;
class Translations;
class Preview;
class Plugins;
class QLabel;
namespace KSyntaxHighlighting {
class SyntaxHighlighter;
}

class SourceEdit final : public QPlainTextEdit {
  public:
    using QPlainTextEdit::QPlainTextEdit;
    double firstLine() const;
    void scrollToLine(double line);
    QString markdownText() const;
};

class Editor final : public KMainWindow {
    Q_OBJECT
  public:
    explicit Editor(Translations &translations, bool noPlugins = false, const QString &pluginDirectory = {});
    ~Editor() override;
    void openPath(const QString &path);
    bool save(bool choose = false);
    void setMode(int mode);
    bool queryClose() override;
    SourceEdit *source;
    Preview *preview = nullptr;

  protected:
    void changeEvent(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

  private:
    void retranslateUi();
    void updatePosition();
    QList<std::pair<QAction *, const char *>> actionLabels;
    KToolBar *toolbar = nullptr;
    QActionGroup *modeActions;
    int currentMode = 1;
    void install(const QString &name, const QString &text);
    void title();
    void colors();
    bool allowReplace();
    std::unique_ptr<Document, decltype(&fastmark_document_free)> doc{fastmark_document_new(), fastmark_document_free};
    KSyntaxHighlighting::Repository syntax;
    KSyntaxHighlighting::SyntaxHighlighter *highlight = nullptr;
    QLabel *position;
    QString path;
    std::unique_ptr<Plugins> plugins;
    bool follow = true, applyingScroll = false;
};
