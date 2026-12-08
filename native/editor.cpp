#include "editor.h"
#include "language.h"
#include "preview.h"
#include "plugins.h"
#include "settings.h"
#ifdef Q_OS_MACOS
#include "mac_titlebar.h"
#endif
#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/SyntaxHighlighter>
#include <KSyntaxHighlighting/Theme>
#include <KToolBar>
#include <QActionGroup>
#include <QApplication>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QScrollBar>
#include <QScopedValueRollback>
#include <QSplitter>
#include <QStatusBar>
#include <QTextBlock>
#include <QToolButton>
#include <QFile>
#include <algorithm>

double SourceEdit::firstLine() const {
    auto *bar = verticalScrollBar();
    if (bar->value() == bar->minimum())
        return 0;
    // Ctrl+End can expose the last line without consuming the bottom document margin.
    if (bar->value() == bar->maximum() || cursorForPosition(viewport()->rect().bottomRight()).atEnd())
        return document()->blockCount();
    const auto block = firstVisibleBlock();
    return block.blockNumber() + double(bar->value() - block.firstLineNumber()) / qMax(1, block.lineCount());
}

void SourceEdit::scrollToLine(double line) {
    auto *bar = verticalScrollBar();
    if (line >= document()->blockCount()) {
        bar->setValue(bar->maximum());
    } else {
        auto block = document()->findBlockByNumber(int(line));
        if (!block.isValid())
            return;
        blockBoundingRect(block); // Resolve soft wraps before using visual line numbers.
        bar->setValue(block.firstLineNumber() + int((line - block.blockNumber()) * block.lineCount()));
    }
}

QString SourceEdit::markdownText() const {
    // Qt's toPlainText() also changes non-breaking spaces to ordinary spaces.
    return document()->toRawText().replace(QChar::ParagraphSeparator, u'\n');
}

static KToolBar *addViewControls(Editor *window, QActionGroup *modes, QAction *open, QAction *save) {
#ifdef Q_OS_MACOS
    if (QGuiApplication::platformName() == "cocoa" && window->menuBar()->isNativeMenuBar()
        && installMacViewSelector(window, modes))
        return nullptr;
#endif
    auto *toolbar = new KToolBar(window, true, false);
    toolbar->setObjectName("mainToolBar");
    toolbar->setMovable(false);
    toolbar->setIconSize(QSize(16, 16));
    toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    window->addToolBar(toolbar);
    for (auto *action : {open, save}) {
        toolbar->addAction(action);
        auto *button = qobject_cast<QToolButton *>(toolbar->widgetForAction(action));
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setAutoRaise(false);
    }
    auto *spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);
    toolbar->addActions(modes->actions());
    return toolbar;
}

Editor::Editor(Translations &translations, bool noPlugins, const QString &pluginDirectory) {
    setAcceptDrops(true);
    resize(1100, 730);
    auto *splitter = new QSplitter(this);
    source = new SourceEdit;
    source->setObjectName("source");
    source->setFrameShape(QFrame::NoFrame);
    auto font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSizeF(qMax(font.pointSizeF(), fontInfo().pointSizeF()));
    source->setFont(font);
    source->document()->setDocumentMargin(18);
    source->setTabStopDistance(QFontMetricsF(font).horizontalAdvance(' ') * 4);
    highlight = new KSyntaxHighlighting::SyntaxHighlighter(source->document());
    highlight->setDefinition(syntax.definitionForName("Markdown"));
    preview = new Preview([this] { return source->markdownText(); }, nullptr);
    splitter->addWidget(source);
    splitter->addWidget(preview);
    splitter->setChildrenCollapsible(false);
    splitter->setSizes({517, 583});
    setCentralWidget(splitter);
    qApp->installEventFilter(this);
    colors();

    auto addMenu = [this](const char *label) {
        auto *menu = menuBar()->addMenu(tr(label));
        actionLabels.append({menu->menuAction(), label});
        return menu;
    };
    auto *fileMenu = addMenu(QT_TR_NOOP("&File"));
    auto *editMenu = addMenu(QT_TR_NOOP("&Edit"));
    auto *viewMenu = addMenu(QT_TR_NOOP("&View"));
    auto add = [this](QMenu *menu, const char *label, const QString &icon, QKeySequence shortcut, auto fn) {
        auto action = menu->addAction(QIcon::fromTheme(icon), tr(label));
        actionLabels.append({action, label});
        action->setShortcut(shortcut);
        connect(action, &QAction::triggered, this, fn);
        return action;
    };
    add(fileMenu, QT_TR_NOOP("New"), "document-new", QKeySequence::New, [this] {
        if (allowReplace()) {
            doc.reset(fastmark_document_new());
            install({}, {});
            if (currentMode == 2)
                setMode(1);
        }
    });
    auto openAction = add(fileMenu, QT_TR_NOOP("Open…"), "document-open", QKeySequence::Open, [this] {
        const auto name = QFileDialog::getOpenFileName(
            this, tr("Open Markdown File"), path, tr("Markdown (*.md *.markdown *.mkd *.mdown);;All Files (*)"));
        if (!name.isEmpty())
            openPath(name);
    });
    auto saveAction = add(fileMenu, QT_TR_NOOP("Save"), "document-save", QKeySequence::Save, [this] { save(); });
    add(fileMenu, QT_TR_NOOP("Save As…"), "document-save-as", QKeySequence::SaveAs, [this] { save(true); });
    fileMenu->addSeparator();
    add(fileMenu, QT_TR_NOOP("Close"), "window-close", QKeySequence::Close, [this] { close(); });
    auto undo = add(editMenu, QT_TR_NOOP("Undo"), "edit-undo", QKeySequence::Undo, [this] { source->undo(); });
    auto redo = add(editMenu, QT_TR_NOOP("Redo"), "edit-redo", QKeySequence::Redo, [this] { source->redo(); });
    undo->setEnabled(false);
    redo->setEnabled(false);
    connect(source, &QPlainTextEdit::undoAvailable, undo, &QAction::setEnabled);
    connect(source, &QPlainTextEdit::redoAvailable, redo, &QAction::setEnabled);

    auto *settings = new QAction(QIcon::fromTheme("configure"), QString(), this);
    settings->setObjectName("settings");
    settings->setShortcut(QKeySequence::Preferences);
    if (QGuiApplication::platformName() == "cocoa" && menuBar()->isNativeMenuBar()) {
        // Cocoa moves this action into the application menu.
        actionLabels.append({settings, QT_TR_NOOP("Settings…")});
        settings->setMenuRole(QAction::PreferencesRole);
        fileMenu->addAction(settings);
    } else {
        auto *settingsMenu = addMenu(QT_TR_NOOP("&Settings"));
        actionLabels.append({settings, QT_TR_NOOP("Configure Fastmark…")});
        settingsMenu->addAction(settings);
    }
    connect(settings, &QAction::triggered, this, [this, &translations] {
        if (editSettings(this)) {
            translations.apply();
            plugins->restoreTranslations();
        }
    });

    modeActions = new QActionGroup(this);
    const QList<const char *> names{QT_TR_NOOP("Editor"), QT_TR_NOOP("Split View"), QT_TR_NOOP("Preview")};
    const QStringList icons{"document-edit", "view-split-left-right", "document-preview"};
    for (int i = 0; i < names.size(); ++i) {
        auto action = add(viewMenu, names[i], icons[i], QKeySequence(QString("Ctrl+%1").arg(i + 1)),
                          [this, i] { setMode(i); });
        action->setObjectName(QString("mode%1").arg(i));
        action->setCheckable(true);
        modeActions->addAction(action);
        action->setChecked(i == currentMode);
    }
    toolbar = addViewControls(this, modeActions, openAction, saveAction);
    viewMenu->addSeparator();
    auto *tracking = new QAction(viewMenu);
    viewMenu->addAction(tracking);
    actionLabels.append({tracking, QT_TR_NOOP("Synchronize Scrolling")});
    tracking->setObjectName("syncScroll");
    tracking->setCheckable(true);
    tracking->setChecked(true);
    connect(tracking, &QAction::toggled, this, [this](bool enabled) {
        follow = enabled;
        preview->setScrollSync(follow && currentMode == 1);
        if (follow)
            preview->follow(source->firstLine());
    });
    connect(source->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        if (!applyingScroll)
            preview->follow(source->firstLine());
    });
    connect(preview, &Preview::scrolledToLine, this, [this](double line) {
        QScopedValueRollback guard(applyingScroll, true);
        source->scrollToLine(line);
    });
    position = new QLabel;
    position->setContentsMargins(8, 0, 8, 0);
    statusBar()->addPermanentWidget(position);
    connect(source, &QPlainTextEdit::cursorPositionChanged, this, &Editor::updatePosition);
    connect(source, &QPlainTextEdit::textChanged, preview, &Preview::edited);
    connect(source->document(), &QTextDocument::modificationChanged, this, [this] { title(); });
    source->document()->setModified(false);
    retranslateUi();
    source->setFocus();
    auto *pluginMenu = addMenu(QT_TR_NOOP("&Plugins"));
    auto *manage = add(pluginMenu, QT_TR_NOOP("Manage Plugins…"), "preferences-plugin", {},
                       [this] { plugins->manage(); });
    manage->setObjectName("managePlugins");
    FastmarkContext context{this, source, pluginMenu, {},
                            [this] { return path; },
                            [this] { return source->markdownText(); },
                            [this](const QString &name) { openPath(name); },
                            [this] { return save(); },
                            [this] { QTimer::singleShot(0, preview, &Preview::refreshPluginBlocks); }};
    plugins = std::make_unique<Plugins>(*this, splitter, std::move(context), noPlugins, pluginDirectory);
}

Editor::~Editor() {
    plugins.reset();
}

void Editor::updatePosition() {
    const auto cursor = source->textCursor();
    position->setText(tr("Line %1, Column %2").arg(cursor.blockNumber() + 1).arg(cursor.positionInBlock() + 1));
}

void Editor::retranslateUi() {
    for (const auto &[action, label] : actionLabels)
        action->setText(tr(label));
    if (toolbar)
        toolbar->setWindowTitle(tr("Toolbar"));
    source->setAccessibleName(tr("Source"));
    preview->setAccessibleName(tr("Preview"));
    preview->viewport()->update();
    updatePosition();
    title();
}

void Editor::colors() {
    if (!highlight)
        return;
    auto sourcePalette = palette();
    for (auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled})
        sourcePalette.setBrush(group, QPalette::Base, palette().brush(group, QPalette::AlternateBase));
    source->setPalette(sourcePalette);
    // AlternateBase can be translucent white on a dark macOS window.
    highlight->setTheme(syntax.defaultTheme(palette().base().color().lightness() < 128
                                                ? KSyntaxHighlighting::Repository::DarkTheme
                                                : KSyntaxHighlighting::Repository::LightTheme));
    if (preview)
        preview->updateColors();
}
bool Editor::eventFilter(QObject *watched, QEvent *event) {
    if (event->type() != QEvent::DragEnter && event->type() != QEvent::DragMove && event->type() != QEvent::Drop)
        return KMainWindow::eventFilter(watched, event);
    // Let Qt route the native drag session, including its target cleanup after each drop.
    auto *target = qobject_cast<QWidget *>(watched);
    if (!target || target->window() != this)
        return KMainWindow::eventFilter(watched, event);

    auto *drop = static_cast<QDropEvent *>(event);
    const auto urls = drop->mimeData()->urls();
    if (std::none_of(urls.cbegin(), urls.cend(), [](const QUrl &url) { return url.isLocalFile(); }))
        return KMainWindow::eventFilter(watched, event);

    drop->ignore();
    if (urls.size() == 1 && drop->possibleActions().testFlag(Qt::CopyAction)) {
        const QString file = urls.front().toLocalFile();
        if (QFileInfo(file).isFile()) {
            drop->setDropAction(Qt::CopyAction);
            drop->accept();
            if (event->type() == QEvent::Drop)
                QTimer::singleShot(0, this, [this, file] { openPath(file); });
        }
    }
    return true;
}

void Editor::changeEvent(QEvent *e) {
    KMainWindow::changeEvent(e);
    if (e->type() == QEvent::LanguageChange)
        retranslateUi();
    if (e->type() == QEvent::PaletteChange)
        colors();
}
void Editor::setMode(int mode) {
    if (currentMode == mode)
        return;
    const bool fromPreview = currentMode == 2;
    currentMode = mode;
    modeActions->actions().at(mode)->setChecked(true);
    preview->setScrollSync(false);
    preview->setActive(mode != 0);
    source->setVisible(mode != 2);
    preview->setVisible(mode != 0);
    if (mode == 1 && follow) {
        preview->setScrollSync(true);
        if (fromPreview)
            preview->readScroll();
        else
            preview->follow(source->firstLine());
    }
    if (mode == 2)
        preview->setFocus();
    else
        source->setFocus();
}
void Editor::title() {
    auto caption = (path.isEmpty() ? tr("Untitled") : QFileInfo(path).fileName()) + "[*]";
    if (QGuiApplication::platformName() != "cocoa")
        caption += " — Fastmark";
    setWindowTitle(caption);
    setWindowModified(source->document()->isModified());
}
void Editor::install(const QString &name, const QString &text) {
    path = name;
    preview->setDocument(path);
    source->setPlainText(text);
    source->document()->setModified(false);
    title();
}
static QByteArray encodePath(const QString &name) {
#ifdef Q_OS_WIN
    return name.toUtf8();
#else
    return QFile::encodeName(name);
#endif
}

void Editor::openPath(const QString &name) {
    if (!allowReplace())
        return;
    char *reply = fastmark_open(doc.get(), encodePath(name).constData());
    const auto result = QJsonDocument::fromJson(QByteArray(reply)).object();
    fastmark_string_free(reply);
    if (result.contains("error")) {
        QMessageBox::warning(this, tr("Cannot Open File"), result["error"].toString());
        return;
    }
    install(QFileInfo(name).absoluteFilePath(), result["text"].toString());
    setMode(2);
}
bool Editor::save(bool choose) {
    QString name = path;
    if (choose || name.isEmpty()) {
        name = QFileDialog::getSaveFileName(this, tr("Save Markdown File"), path.isEmpty() ? tr("Untitled.md") : path,
                                            tr("Markdown (*.md *.markdown);;All Files (*)"));
        if (name.isEmpty())
            return false;
    }
    const auto bytes = source->markdownText().toUtf8();
    if (char *error =
            fastmark_save(doc.get(), encodePath(name).constData(), bytes.constData(), bytes.size())) {
        const auto msg = QString::fromUtf8(error);
        fastmark_string_free(error);
        QMessageBox::warning(this, tr("Save Failed"), msg);
        return false;
    }
    if (name != path) {
        path = name;
        preview->setDocument(path);
    }
    source->document()->setModified(false);
    title();
    return true;
}
bool Editor::allowReplace() {
    if (!source->document()->isModified())
        return true;
    auto answer = QMessageBox::warning(this, tr("Save Changes"), tr("Save changes to the current document?"),
                                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                       QMessageBox::Save);
    return answer == QMessageBox::Discard || (answer == QMessageBox::Save && save());
}
bool Editor::queryClose() {
    return allowReplace();
}

void initResources() {
    Q_INIT_RESOURCE(assets);
}
void prepareQt(bool software) {
    if (software)
        QCoreApplication::setAttribute(Qt::AA_UseSoftwareOpenGL);
    initResources();
    QCoreApplication::setOrganizationName("Fastmark");
    QCoreApplication::setApplicationName("fastmark");
    QGuiApplication::setDesktopFileName("fastmark");
}
extern "C" int fastmark_kde_run(char *program, const char *file, bool software, bool noPlugins) {
    prepareQt(software);
    int argc = 1;
    char *argv[] = {program, nullptr};
    QApplication app(argc, argv);
    Translations translations;
    QGuiApplication::setApplicationDisplayName("Fastmark");
    QApplication::setWindowIcon(QIcon::fromTheme("fastmark", QIcon(":/fastmark/fastmark.svg")));
    QPointer<Editor> window = new Editor(translations, noPlugins);
    window->show();
    if (file) {
#ifdef Q_OS_WIN
        window->openPath(QString::fromUtf8(file));
#else
        window->openPath(QFile::decodeName(file));
#endif
    }
    const auto result = app.exec();
    delete window.data();
    return result;
}
