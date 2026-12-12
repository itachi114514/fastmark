// This archive member is referenced only by Rust's GUI integration test.
#include "editor.h"
#include "language.h"
#include "plugincatalog.h"
#include "settings.h"
#include "formula.h"
#include <jkqtmathtext/jkqtmathtext.h>
#include "preview.h"
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QClipboard>
#include <QListWidget>
#include <QTreeWidget>
#include <QToolButton>
#include <QTabWidget>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSplitter>
#include <QStatusBar>
#include <QDebug>
#include <QDialogButtonBox>
#include <QSettings>
#include <QPushButton>
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QScreen>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QThread>
#include <QTextBlock>
#include <QTextTable>
#include <QImage>
#include <QDir>
#include <QWindow>
#include <cstdio>
#include <stdexcept>

void prepareQt(bool);
static void require(bool ok, const char *detail) {
    if (!ok)
        throw std::runtime_error(detail);
}
static void tick(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}
// Inspect the same lazy blocks that the viewport drew, without forcing offscreen layout.
struct PreviewProbe {
    static int count(Preview *v) { return int(v->entries.size()); }
    static int cached(Preview *v) { return v->layouts.size(); }
    static BlockDocument *block(Preview *v, int i) {
        return i >= 0 && i < count(v) ? v->layouts.object(v->entries[i].key) : nullptr;
    }
    static bool current(Preview *v) { return v->displayed == v->revision; }
    static int atLine(Preview *v, int line) {
        double fraction;
        return int(fastmark_block_at(v->shown.get(), line, &fraction));
    }
    static void jump(Preview *v, int index, double fraction) {
        v->layout(index);
        v->verticalScrollBar()->setValue(v->top(index) + qRound(fraction * v->entries[index].height));
    }
    static double fraction(Preview *v) { return v->anchor().fraction; }
};
static void until(const std::function<bool()> &predicate, const char *detail = "preview condition timed out") {
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < 20000)
        tick(5);
    require(predicate(), detail);
}
static void checkPreviewReactivation() {
    QString markdown = "# Original";
    int snapshots = 0;
    Preview v(
        [&] {
            ++snapshots;
            return markdown;
        },
        nullptr);
    v.show();
    until([&] { return PreviewProbe::block(&v, 0); });
    const auto initial = snapshots;
    v.setActive(false);
    v.setActive(true);
    tick(100);
    require(snapshots == initial, "unchanged preview was parsed again");
    v.setActive(false);
    markdown = "# Updated";
    v.edited();
    v.setActive(true);
    v.setActive(false);
    v.setActive(true);
    until([&] {
        auto *doc = PreviewProbe::block(&v, 0);
        return doc && doc->toPlainText() == "Updated";
    });
    require(snapshots == initial + 1, "duplicate parse after hidden edit");
}
static void checkFormulaLayouts() {
    JKQTMathText math;
    auto sameLayout = [&](const QString &tex, const QString &expected, bool display = true) {
        require(parseFormula(math, tex, display), "formula must parse");
        const auto image = math.drawIntoImage(false, Qt::transparent);
        require(math.parse("$" + expected + "$") && math.getErrorList().isEmpty(),
                "reference formula must parse");
        require(!image.isNull() && image == math.drawIntoImage(false, Qt::transparent),
                qPrintable("native formula layout differs from the reference for " + tex));
    };
    sameLayout(
        R"(A_s=\begin{pmatrix}1&27\\0&1\end{pmatrix},\qquad A_s v=\begin{pmatrix}1+2\cdot27\\2\end{pmatrix})",
        R"(A_s=\left(\begin{array}{cc}1&27\\0&1\end{array}\right),\qquad A_s v=\left(\begin{array}{c}1+2\cdot27\\2\end{array}\right))");
    sameLayout(
        R"(\begin{array}{lr}123&456\\7&\begin{bmatrix}1&\begin{matrix}234\\5\end{matrix}\\678&9\end{bmatrix}\end{array})",
        R"(\begin{array}{lr}123&456\\7&\left[\begin{array}{cc}1&\begin{array}{c}234\\5\end{array}\\678&9\end{array}\right]\end{array})");
    sameLayout(R"(\begin{aligned}x&=y&a&=b\\u+v&=w&f(x)&=g\end{aligned})",
               R"(\begin{array}{rlrl}x&=y&a&=b\\u+v&=w&f(x)&=g\end{array})");
    sameLayout(R"(\begin{gathered}x=1\\y+z=2\end{gathered})", R"(\begin{array}{c}x=1\\y+z=2\end{array})");
    sameLayout(R"(\left\lVert v\right\rVert_2+x)", R"(\left\| v\right\|_2+x)");
    sameLayout(R"(\left\lbrace x\right\rbrace_i+\lvert y\rvert)", R"(\left\{ x\right\}_i+| y|)");
    sameLayout(R"(\left(0,1\right]+y)", R"(\left(\left.0,1\right]\right.+y)");
    sameLayout(R"(\sum_1^n+\int_0^1+\int\limits_a^b)", R"(\textstyle \sum\nolimits_1^n+\int\nolimits_0^1+\int\limits_a^b)", false);
    sameLayout(R"({\textstyle\sum_1^n}+\sum_1^n)", R"({\textstyle\sum\nolimits_1^n}+\userfont{Fastmark Display}{\textup{∑}}\limits_1^n)");
    sameLayout(R"(\frac{\sum_i x}{a_{\sum_j y}})", R"(\frac{\sum\nolimits_i x}{a_{\sum\nolimits_j y}})");
    sameLayout(R"(\sqrt[3]x+\binom nk+\hat y)", R"(\sqrt[3]{x}+\binom{n}{k}+\hat{y})");
    sameLayout(R"(\overbrace{x+y}^n+\underbrace{x+y}_m)", R"(\overbrace{x+y}{n}+\underbrace{x+y}{m})");
    sameLayout(R"(a\overset{!}{=}b\underset{?}{=}c)", R"(a\overset{=}{!}b\underset{=}{?}c)");
    sameLayout(R"(a\bmod n+\mathcal F)", R"(a\;\mathrm{mod}\; n+\mathcal{F})");
    sameLayout(R"(∫_0^1 f(x)+∏)", R"(\userfont{Fastmark Display}{\textup{∫}}\nolimits_0^1 f(x)+\userfont{Fastmark Display}{\textup{∏}})");
    sameLayout(R"(∑n)", R"(\textstyle \sum n)", false);
    sameLayout(R"(\text{∑}+\mathrm{sin})", R"(\text{∑}+\mathrm{sin})");
    sameLayout(R"(\sqrt[\sum_i x]{x}+\begin{matrix}\prod_j y\end{matrix})",
               R"(\sqrt[\sum\nolimits_i x]{x}+\begin{array}{c}\prod\nolimits_j y\end{array})");
    sameLayout(R"(\overbrace{a+b+c+d}^{\sum_i x})", R"(\overbrace{a+b+c+d}{\sum\nolimits_i x})");
    auto formulaImage = [&](const QString &tex, bool display) {
        require(parseFormula(math, tex, display), "typography probe must parse");
        return math.drawIntoImage(false, Qt::transparent);
    };
    sameLayout(R"(f'(x)+f''(x)+f'''(x))", R"(f^{\mathrm{′}}(x)+f^{\mathrm{′′}}(x)+f^{\mathrm{′′′}}(x))");
    sameLayout(R"(x_i'+x'_i+x'^2+x'^{g'})", R"(x_i^{\mathrm{′}}+x^{\mathrm{′}}_i+x^{\mathrm{′}2}+x^{\mathrm{′}g^{\mathrm{′}}})");
    sameLayout(R"(x'^\frac12)", R"(x^{\mathrm{′}\frac{1}{2}})");
    sameLayout(R"(\text{Euler's}+\textit{Euler's})", R"(\text{Euler's}+\textit{Euler's})");
    sameLayout(R"(x^\prime+y^{\prime\prime})", R"(x^{\mathrm{′}}+y^{\mathrm{′}\mathrm{′}})");
    sameLayout(R"(\mathcal F)", R"(\userfont{Fastmark Calligraphic}{\textup{F}})");
    sameLayout(R"(\hat\imath+\hat\jmath)", QStringLiteral("\\hat{\\mathit{\uE131}}+\\hat{\\mathit{\uE237}}"));
    require(formulaImage(R"(\imath)", true) != formulaImage("i", true) &&
            formulaImage(R"(\jmath)", true) != formulaImage("j", true), "dotless math letters");
    sameLayout(R"(\nexists x\in\complement A)", R"(\userfont{Fastmark Variants}{\textup{∄}} x\in\userfont{Fastmark Variants}{\textup{∁}} A)");
    sameLayout(R"(\mathscr F+\mathfrak{RI})", R"(\userfont{Fastmark Script}{\textup{F}}+\userfont{Fastmark Fraktur}{\textup{RI}})");
    for (bool display : {false, true}) {
        require(formulaImage(R"(\mathscr{F})", display) != formulaImage(R"(\mathfrak{F})", display), "distinct script and fraktur");
        require(formulaImage(R"(P\land Q)", display) == formulaImage(R"(P\wedge Q)", display) &&
                formulaImage(R"(P\land Q)", display) != formulaImage(R"(P\cap Q)", display), "logical AND");
        require(formulaImage(R"(P\lor Q)", display) == formulaImage(R"(P\vee Q)", display) &&
                formulaImage(R"(P\lor Q)", display) != formulaImage(R"(P\cup Q)", display), "logical OR");
        require(formulaImage("x'", display) == formulaImage(R"(x^{\prime})", display), "equivalent derivative primes");
        require(formulaImage(R"(\mathcal{F})", display) != formulaImage("F", display), "distinct calligraphic capital");
        require(formulaImage(R"(\emptyset)", display) != formulaImage(R"(\varnothing)", display), "distinct empty sets");
    }
    for (const auto command : {R"(\int)", R"(\sum)", R"(\prod)"}) {
        const auto small = formulaImage(command, false);
        const auto large = formulaImage(command, true);
        require(large.height() > small.height() * 1.2, "display operator must be larger than its inline form");
    }
    require(formulaImage(R"(\lim_{n\to\infty}a_n)", false).height() < formulaImage("x", false).height() * 5,
            "infinity in a limit must fit the surrounding line");
    require(formulaImage("f", true) != formulaImage(R"(\mathrm{f})", true), "variables must have a distinct italic face");
    require(parseFormula(math, R"(a\xleftarrow[g]{\text{long label}}b)", true), "double-labelled arrow");
    require(!parseFormula(math, R"(\unknowncommand{x})", true), "unsupported instructions must preserve source fallback");
}
// Count separate strokes that span nearly the full height of the rendered formula.
static int fullHeightRules(const QImage &image) {
    int rules = 0;
    bool previous = false;
    for (int x = 0; x < image.width(); ++x) {
        int run = 0, longest = 0;
        for (int y = 0; y < image.height(); ++y) {
            run = qAlpha(image.pixel(x, y)) > 40 ? run + 1 : 0;
            longest = qMax(longest, run);
        }
        const bool tall = longest > image.height() * 0.7;
        rules += tall && !previous;
        previous = tall;
    }
    return rules;
}

static void checkStretchyDelimiters() {
    JKQTMathText math;
    math.setFontPointSize(24);
    auto render = [&](const QString &tex) {
        require(parseFormula(math, tex, true), "stretchy delimiter formula must parse");
        return math.drawIntoImage(false, Qt::transparent, 2);
    };
    require(fullHeightRules(render(R"(\left|a\middle|\frac{x}{\frac{y}{z}}\middle\Vert b\right|)")) == 5,
            "both middle delimiters must match the outer pair");
    require(fullHeightRules(render(R"(\left|x\middle|\frac{1}{\left|b\middle|c\right|}\right|)")) == 3,
            "inner middle bar must size to its own group");
    require(fullHeightRules(render(R"(\left.\frac{x}{\frac{y}{z}}\middle|a\right.)")) == 1,
            "middle bar must grow between invisible delimiters");
    for (bool above : {true, false}) {
        const auto brace = above ? QStringLiteral("\\overbrace") : QStringLiteral("\\underbrace");
        const auto image = render(brace + "{xxxxxx}");
        auto edge = [&](int x) {
            for (int d = 0; d < image.height(); ++d) {
                if (qAlpha(image.pixel(x, above ? d : image.height() - d - 1)) > 64)
                    return d;
            }
            return image.height();
        };
        require(edge(image.width() / 4) - edge(image.width() / 2) >= 4, "brace must have a visible central cusp");
        const auto wide = render(brace + (above ? "{x}^{\\text{a long label}}" : "{x}_{\\text{a long label}}"));
        for (int y = 0; y < wide.height(); ++y)
            require(!qAlpha(wide.pixel(0, y)) && !qAlpha(wide.pixel(wide.width() - 1, y)),
                    "a wide label must not push the brace outside the image");
    }
}

static void checkFormulaExamples(const QString &path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "open formula examples");
    const auto bytes = file.readAll();
    std::unique_ptr<Rendered, decltype(&fastmark_render_free)> rendered(
        fastmark_render(bytes.constData(), bytes.size()), fastmark_render_free);
    const BlockStyle style{QApplication::font(), QApplication::palette(), {}, 650, 1};
    int images = 0;
    for (size_t i = 0; i < fastmark_block_count(rendered.get()); ++i) {
        size_t length;
        const auto data = fastmark_block(rendered.get(), i, &length);
        const auto doc = layoutBlock({data, length}, style);
        for (auto block = doc->begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it)
                images += it.fragment().charFormat().isImageFormat();
        }
    }
    require(images == 48, "each of the 48 Markdown formulas should produce an image");
}
static void checkQuotesAndTasks() {
    const QString markdown = QStringLiteral("> 仪器读数保留三位小数。\n>\n"
                                            "> > 原样记录：`$x^2$`；行内排版：$x^2$；转义的货币符号：\\$25。\n"
                                            ">\n> 继续记录。\n\n- [x] 确认采样间隔\n- [ ] 比较两种帧长的频谱");
    Preview view([&] { return markdown; }, nullptr);
    view.resize(480, 260);
    view.show();
    for (bool dark : {false, true}) {
        auto palette = view.palette();
        palette.setColor(QPalette::Base, dark ? QColor("#141517") : QColor("#ffffff"));
        palette.setColor(QPalette::Text, dark ? Qt::white : Qt::black);
        palette.setColor(QPalette::PlaceholderText, dark ? QColor("#a4a9b0") : QColor("#606970"));
        palette.setColor(QPalette::Link, QColor("#2196ef"));
        palette.setColor(QPalette::Highlight, QColor("#2376b4"));
        palette.setColor(QPalette::HighlightedText, Qt::white);
        palette.setColor(QPalette::AlternateBase, dark ? QColor("#222428") : QColor("#ededed"));
        palette.setColor(QPalette::Window, palette.base().color());
        palette.setColor(QPalette::WindowText, palette.text().color());
        palette.setColor(QPalette::Button, palette.alternateBase().color());
        palette.setColor(QPalette::ButtonText, palette.text().color());
        view.setPalette(palette);
        view.updateColors();
        until([&] { return PreviewProbe::block(&view, 1); });
        auto *doc = PreviewProbe::block(&view, 0);
        require(doc->quoteRules.size() == 2, "nested quote rules");
        const auto outer = doc->quoteRules[0], inner = doc->quoteRules[1];
        require(outer.left() < inner.left() && outer.top() < inner.top() && outer.bottom() > inner.bottom(),
                "quote rules must cover their own paragraphs");
        require(PreviewProbe::block(&view, 1)->quoteRules.isEmpty(), "rule leaked into following paragraph");
        auto *tasks = PreviewProbe::block(&view, 1);
        QList<QImage> indicators;
        QStringList labels;
        for (auto block = tasks->begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const auto fmt = it.fragment().charFormat();
                if (fmt.isImageFormat()) {
                    labels << fmt.property(QTextFormat::ImageAltText).toString();
                    indicators << tasks->resource(QTextDocument::ImageResource, QUrl(fmt.toImageFormat().name()))
                                      .value<QImage>();
                }
            }
        }
        require(labels == QStringList{"☑", "☐"}, "task markers must keep their copyable states");
        require(!indicators[0].isNull() && !indicators[1].isNull() && indicators[0] != indicators[1],
                "checked and unchecked indicators must be visually distinct");
        const auto shot = view.viewport()->grab().toImage();
        const auto ink = palette.link().color().rgb();
        bool bothRules = false;
        const int step = qRound((inner.x() - outer.x()) * shot.devicePixelRatio());
        for (int y = 0; y < shot.height() && !bothRules; ++y) {
            for (int x = 0; x + step < shot.width(); ++x) {
                if (shot.pixel(x, y) == ink && shot.pixel(x + step, y) == ink) {
                    bothRules = true;
                    break;
                }
            }
        }
        require(bothRules, "quote rules must be visible");
        const auto shots = qEnvironmentVariable("FASTMARK_TEST_SNAPSHOTS");
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            require(shot.save(shots + (dark ? "/quotes-and-tasks-dark.png" : "/quotes-and-tasks-light.png")),
                    "save quote capture");
        }
    }
}
static void writeFile(const QString &path, const QByteArray &bytes) {
    QFile f(path);
    require(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(), "write fixture");
}
static bool dropFiles(QWidget *target, const QList<QUrl> &urls) {
    auto *window = target->window();
    const QPoint point = target->mapTo(window, target->rect().center());
    QMimeData mime;
    mime.setUrls(urls);
    const auto actions = Qt::CopyAction | Qt::MoveAction;
    QDragEnterEvent enter(point, actions, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window->windowHandle(), &enter);
    if (!enter.isAccepted())
        return false;
    QDragMoveEvent move(point, actions, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window->windowHandle(), &move);
    if (!move.isAccepted())
        return false;
    QDropEvent drop(point, actions, &mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(window->windowHandle(), &drop);
    return drop.isAccepted() && drop.dropAction() == Qt::CopyAction;
}
// KDE may insert a keyboard mnemonic into these translated action labels.
static void requireActionText(QAction *action, const QString &expected) {
    const auto raw = action->text();
    if (QString(raw).remove('&') != expected)
        throw std::runtime_error(QStringLiteral("Action %1: expected '%2', got '%3'")
                                     .arg(action->objectName(), expected, raw).toStdString());
}

static void checkLanguageSettings(Editor &window, bool systemChinese) {
    const auto draft = window.source->markdownText();
    const auto cursor = window.source->textCursor();
    auto *mode = window.findChild<QAction *>("mode1");
    auto *settings = window.findChild<QAction *>("settings");
    require(settings && mode, "settings and split view actions");
    const bool nativeMac = QGuiApplication::platformName() == "cocoa" && window.menuBar()->isNativeMenuBar();
    auto checkMenu = [&](bool chinese) {
        const auto title = chinese ? "设置(&S)" : "&Settings";
        QMenu *menu = nullptr;
        for (auto *entry : window.menuBar()->actions()) {
            if (entry->text() == title)
                menu = entry->menu();
        }
        if (nativeMac) {
            require(!menu && settings->menuRole() == QAction::PreferencesRole, "macOS application settings menu");
            requireActionText(settings, chinese ? "设置…" : "Settings…");
        } else {
            require(menu && menu->actions().contains(settings), "top-level Settings menu");
            requireActionText(settings, chinese ? "配置 Fastmark…" : "Configure Fastmark…");
        }
    };
    auto select = [&](const QString &before, const QString &after, bool accept) {
        bool found = false;
        QTimer::singleShot(0, &window, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            auto *combo = dialog->findChild<QComboBox *>();
            auto *buttons = dialog->findChild<QDialogButtonBox *>();
            found = combo && buttons && combo->currentData() == before && combo->findData(after) >= 0
                    && dialog->windowTitle() == (fastmark_uses_chinese() ? "设置" : "Settings");
            if (!found) {
                dialog->reject();
                return;
            }
            combo->setCurrentIndex(combo->findData(after));
            buttons->button(accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
        });
        settings->trigger();
        tick(10);
        require(found, "localized settings dialog and saved selection");
        require(savedInterfaceLanguage() == (accept ? after : before), "persisted interface language");
    };
    select("system", "zh_CN", true);
    require(fastmark_uses_chinese(), "switch to Chinese");
    requireActionText(mode, "双栏");
    select("zh_CN", "en", false);
    require(fastmark_uses_chinese(), "cancel language change");
    checkMenu(true);
    select("zh_CN", "en", true);
    require(!fastmark_uses_chinese(), "switch to English");
    requireActionText(mode, "Split View");
    checkMenu(false);
    select("en", "system", true);
    require(fastmark_uses_chinese() == systemChinese, "restore system language");
    require(window.source->markdownText() == draft && window.source->textCursor() == cursor &&
                window.source->document()->isModified() && mode->isChecked(),
            "settings changed the draft or view");
}

static QAction *pluginAction(Editor &window, const QString &name) {
    for (auto *menu : window.menuBar()->findChildren<QMenu *>()) {
        for (auto *action : menu->actions()) {
            if (action->objectName() == name)
                return action;
        }
    }
    return nullptr;
}

static void checkPlugins(Translations &translations, const QString &root, const QString &examples) {
    QDir dir(root);
    require(dir.mkpath("paper") && dir.mkpath("broken"), "create test plugin folders");
    QFile paper(examples + "/../plugins/paper/plugin.json");
    require(paper.open(QIODevice::ReadOnly), "read example theme");
    auto theme = QJsonDocument::fromJson(paper.readAll()).object();
    for (const auto &asset : {"fastmark_zh_CN.qm", "math/Script.ttf"}) {
        QFile file(QString(":/fastmark/") + asset);
        require(file.open(QIODevice::ReadOnly), "read translation and font fixtures");
        writeFile(dir.filePath("paper/" + QFileInfo(file).fileName()), file.readAll());
    }
    theme["translation"] = "fastmark_zh_CN.qm";
    theme["fonts"] = QJsonArray{"Script.ttf"};
    theme["sourceFont"] = "Fastmark Script";
    writeFile(dir.filePath("paper/plugin.json"), QJsonDocument(theme).toJson());
    writeFile(dir.filePath("broken/plugin.json"), R"({"api":999,"name":"Incompatible"})");
    Editor window(translations, false, root);
    window.show();
    const auto original = window.palette().base().color();
    auto *mode = window.findChild<QAction *>("mode1");
    const auto originalLabel = mode->text().remove('&');
    auto *split = qobject_cast<QSplitter *>(window.centralWidget());
    auto *manage = window.findChild<QAction *>("managePlugins");
    require(manage && split, "plugin manager action");
    auto select = [&](bool enabled) {
        bool found = false;
        QTimer::singleShot(0, &window, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            auto *list = dialog->findChild<QTreeWidget *>("installedPlugins");
            auto *toggle = dialog->findChild<QPushButton *>("togglePlugin");
            auto *remove = dialog->findChild<QPushButton *>("uninstallPlugin");
            found = list->topLevelItemCount() == 3;
            for (int i = 0; i < list->topLevelItemCount(); ++i) {
                auto *item = list->topLevelItem(i);
                const auto id = item->data(0, Qt::UserRole).toString();
                list->setCurrentItem(item);
                const auto light = item->icon(1).pixmap(14, 14).toImage();
                found &= !light.isNull();
                if (id == "broken")
                    found &= !toggle->isEnabled() && remove->isEnabled();
                else {
                    toggle->click();
                    found &= list->currentItem()->icon(1).pixmap(14, 14).toImage() != light;
                    found &= QSettings().value("plugins/enabled").toStringList().contains(id) == enabled;
                }
            }
            dialog->reject();
        });
        manage->trigger();
        require(found, "immediate enable/disable and uninstall available for broken manifests");
    };
    window.source->insertPlainText(QStringLiteral("!! 你好"));
    const auto originalText = window.source->markdownText();
    const auto hasPreview = [&](const QString &text) {
        auto *doc = PreviewProbe::block(window.preview, 0);
        return PreviewProbe::current(window.preview) && doc && doc->toPlainText() == text;
    };
    until([&] { return hasPreview(originalText); }, "built-in rendering before or after enabling Markdown Tools");
    select(true);
    until([&] { return hasPreview(QStringLiteral("!  你好")); }, "native plugin callout rendering");
    require(window.palette().base().color() == QColor("#fffaf0") && split->orientation() == Qt::Vertical,
            "live theme and layout");
    require(window.preview->font().family() == "serif" && window.source->font().family() == "Fastmark Script",
            "preview and source fonts");
    requireActionText(mode, "双栏");
    auto *copy = pluginAction(window, "copyMarkdown");
    auto *paste = pluginAction(window, "pasteMarkdown");
    require(copy && paste, "loaded native plugin actions");
    if (QGuiApplication::platformName() == "offscreen") {
        copy->trigger();
        require(QApplication::clipboard()->mimeData()->data("text/markdown") == originalText.toUtf8(),
                "export Markdown to another application");
        paste->trigger();
        require(window.source->markdownText() == originalText + originalText, "import Markdown at cursor");
        window.source->undo();
        require(window.source->markdownText() == originalText, "undo clipboard insertion");
    }
    {
        Editor recovered(translations, true, root);
        require(!pluginAction(recovered, "copyMarkdown") && recovered.palette().base().color() == original,
                "recovery mode bypasses enabled plugins");
        Editor restarted(translations, false, root);
        require(pluginAction(restarted, "copyMarkdown") && restarted.palette().base().color() == QColor("#fffaf0"),
                "restore enabled plugins on startup");
    }
    select(false);
    until([&] { return hasPreview(originalText); }, "built-in rendering before or after enabling Markdown Tools");
    require(!pluginAction(window, "copyMarkdown") && split->orientation() == Qt::Horizontal &&
                window.palette().base().color() == original, "deactivate plugin contributions");
    requireActionText(mode, originalLabel);
    require(window.source->document()->isModified() && window.source->document()->isUndoAvailable() &&
                window.source->markdownText() == originalText, "preserve draft and undo history");
    select(true);
    until([&] { return hasPreview(QStringLiteral("!  你好")); }, "native plugin callout rendering");
    select(false);
    require(QSettings().value("plugins/enabled").toStringList().isEmpty(), "persist disabled plugins");
    QSettings().setValue("plugins/enabled", QStringList{"broken", "markdown-tools", "missing"});
    {
        Editor partial(translations, false, root);
        require(pluginAction(partial, "copyMarkdown") && !partial.statusBar()->currentMessage().isEmpty(),
                "a missing or incompatible startup plugin leaves working plugins available");
    }
    QSettings().remove("plugins/enabled");
}

static QStringList installFromTestCatalog(const QString &catalog, const QDir &root, const QString &name) {
    QStringList ids;
    std::unique_ptr<QWidget> page(createPluginCatalog(nullptr, {root}, [&](const QString &id) { ids.append(id); },
                                                       QUrl::fromLocalFile(catalog)));
    page->show();
    auto *list = page->findChild<QListWidget *>("catalogList");
    auto *button = page->findChild<QPushButton *>("catalogInstall");
    until([&] { return list->count() > 0; }, "load test catalog");
    const auto matches = list->findItems(name + "\n", Qt::MatchStartsWith);
    require(!matches.isEmpty(), "catalog contains requested plugin");
    list->setCurrentItem(matches.first());
    require(button->isEnabled(), "available plugin can be installed");
    button->click();
    until([&] { return list->isEnabled(); }, "finish catalog install");
    require(ids.isEmpty() || !button->isEnabled(), "catalog prevents duplicate installation");
    return ids;
}

static void clickUninstall(QDialog *dialog, bool confirm) {
    QTimer::singleShot(0, dialog, [confirm] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box)
            return;
        for (auto *button : box->buttons()) {
            if (box->buttonRole(button) == (confirm ? QMessageBox::DestructiveRole : QMessageBox::RejectRole)) {
                button->click();
                return;
            }
        }
        box->reject();
    });
    dialog->findChild<QPushButton *>("uninstallPlugin")->click();
}

static void checkPluginInstallation(Translations &translations, const QString &examples, const QDir &packages) {
    QTemporaryDir work;
    require(work.isValid(), "plugin installation fixture");
    const QDir root(work.filePath("installed"));
    const QDir external(work.filePath("external"));
    require(external.mkpath("sample/resources") && external.mkpath("invalid"), "drop source folders");
    const auto manifest = external.filePath("sample/plugin.json");
    writeFile(manifest, R"({"api":1,"name":"Sample"})");
    writeFile(external.filePath("sample/resources/text"), "content");
    Editor window(translations, false, root.path());
    window.show();
    tick(10);
    bool copied = false;
    bool refreshed = false;
    QTimer::singleShot(0, &window, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto *list = dialog->findChild<QTreeWidget *>("installedPlugins");
        copied = dropFiles(dialog, {QUrl::fromLocalFile(external.filePath("sample")),
                                    QUrl::fromLocalFile(external.filePath("invalid"))}) &&
                 list->topLevelItemCount() == 1 && list->currentItem()->text(0) == "Sample" &&
                 QSettings().value("plugins/enabled").toStringList().isEmpty();
        auto *refresh = dialog->findChild<QToolButton *>("refreshPlugins");
        if (refresh && refresh->isVisible() && !refresh->icon().isNull() && root.mkdir("manual")) {
            refresh->click();
            refreshed = list->topLevelItemCount() == 2 && list->currentItem() && list->currentItem()->text(0) == "Sample";
        }
        dialog->reject();
    });
    window.findChild<QAction *>("managePlugins")->trigger();
    require(copied && QFileInfo::exists(manifest) && root.exists("sample/resources/text") && !root.exists("invalid"),
            "drop copies valid folders, keeps source and leaves installed plugins disabled");
    require(refreshed, "refresh icon rescans plugin folders and preserves selection");
    writeFile(manifest, R"({"api":1,"name":"Replacement"})");
    require(!installPluginFolder({root}, external.filePath("sample")).isEmpty(), "duplicate plugin rejected");
    QFile saved(root.filePath("sample/plugin.json"));
    require(saved.open(QIODevice::ReadOnly) && saved.readAll().contains("Sample"), "existing installation preserved");
    require(installPluginFolder({root}, packages.filePath("markdown-tools")).isEmpty() &&
                !pluginAction(window, "copyMarkdown"), "install compiled native plugin without activating it");
    const auto catalog = QDir(examples).absoluteFilePath("../plugins/catalog.json");
    // Exercise recovery without depending on the availability of GitHub.
    const auto missing = work.filePath("retry-catalog.json");
    {
        std::unique_ptr<QWidget> page(createPluginCatalog(&window, {root}, [](const QString &) {}, QUrl::fromLocalFile(missing)));
        page->show();
        auto *retry = page->findChild<QPushButton *>("catalogRetry");
        auto *install = page->findChild<QPushButton *>("catalogInstall");
        until([&] { return retry->isVisible(); }, "catalog offers retry on failure");
        require(!install->isVisible() && QFile::copy(catalog, missing), "prepare catalog retry");
        retry->click();
        until([&] { return install->isVisible() && install->isEnabled(); }, "retry loads the catalog");
    }
    require(installFromTestCatalog(catalog, root, "Paper") == QStringList{"paper"} && root.exists("paper/plugin.json"),
            "install Paper from repository");
    require(installFromTestCatalog(catalog, root, "Midnight") == QStringList{"midnight"} && root.exists("midnight/plugin.json"),
            "install Midnight from repository");
    bool removed = false;
    QTimer::singleShot(0, &window, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto *list = dialog->findChild<QTreeWidget *>("installedPlugins");
        auto *toggle = dialog->findChild<QPushButton *>("togglePlugin");
        const auto matches = list->findItems("Markdown Tools", Qt::MatchExactly);
        if (!matches.isEmpty()) {
            list->setCurrentItem(matches.first());
            toggle->click();
            clickUninstall(dialog, false);
            const bool kept = root.exists("markdown-tools") && pluginAction(window, "copyMarkdown");
            clickUninstall(dialog, true);
            removed = kept && !root.exists("markdown-tools") && !pluginAction(window, "copyMarkdown") &&
                      !QSettings().value("plugins/enabled").toStringList().contains("markdown-tools") &&
                      list->findItems("Markdown Tools", Qt::MatchExactly).isEmpty();
        }
        dialog->reject();
    });
    window.findChild<QAction *>("managePlugins")->trigger();
    require(removed && installPluginFolder({root}, packages.filePath("markdown-tools")).isEmpty(),
            "cancel keeps active plugin, uninstall removes contributions and installed copy, reinstall succeeds");
    const auto badCatalog = external.filePath("catalog.json");
    writeFile(badCatalog, R"({"api":1,"plugins":[{"id":"invalid","name":"Invalid","files":{"plugin.json":")" +
              QByteArray(64, '0') + R"("}}]})");
    writeFile(external.filePath("invalid/plugin.json"), R"({"api":1,"name":"Invalid"})");
    require(installFromTestCatalog(badCatalog, root, "Invalid").isEmpty() && !root.exists("invalid"),
            "a failed catalog hash check leaves no partial installation");
}

#ifdef Q_OS_LINUX
static void checkLinuxPluginFolders(Translations &translations, const QDir &data) {
    const auto current = QStringLiteral("fastmark/plugins/layout");
    const auto previous = QStringLiteral("Fastmark/fastmark/plugins/");
    require(data.mkpath(current) && data.mkpath(previous + "layout") && data.mkpath(previous + "typeface"),
            "create Linux plugin fixtures");
    writeFile(data.filePath(current + "/plugin.json"), R"({"api":1,"name":"Layout","split":"vertical"})");
    writeFile(data.filePath(previous + "layout/plugin.json"), R"({"api":1,"name":"Layout","split":"horizontal"})");
    writeFile(data.filePath(previous + "typeface/plugin.json"), R"({"api":1,"name":"Typeface","previewFont":"serif"})");
    QSettings().setValue("plugins/enabled", QStringList{"layout", "typeface"});
    Editor window(translations);
    auto *split = qobject_cast<QSplitter *>(window.centralWidget());
    require(split && split->orientation() == Qt::Vertical, "prefer the flat XDG plugin path");
    require(window.preview->font().family() == "serif", "load enabled plugins from the legacy path");
    // Uninstall the selected copy. A shadowed legacy copy must remain disabled.
    bool removedCopies = false;
    QTimer::singleShot(0, &window, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto *list = dialog->findChild<QTreeWidget *>("installedPlugins");
        auto matches = list->findItems("Layout", Qt::MatchExactly);
        if (!matches.isEmpty()) {
            list->setCurrentItem(matches.first());
            clickUninstall(dialog, true);
            removedCopies = !data.exists(current) && data.exists(previous + "layout/plugin.json") &&
                            split->orientation() == Qt::Horizontal &&
                            !QSettings().value("plugins/enabled").toStringList().contains("layout");
            clickUninstall(dialog, true);
            removedCopies &= !data.exists(previous + "layout") && window.preview->font().family() == "serif";
        }
        dialog->reject();
    });
    window.findChild<QAction *>("managePlugins")->trigger();
    require(removedCopies, "uninstall current and legacy copies separately, preserve other plugins");
    QSettings().remove("plugins/enabled");
}
#endif

extern "C" int fastmark_kde_test(bool software, const char *longExample, const char *pluginPackages) {
    prepareQt(software);
    char name[] = "fastmark-test";
    int argc = 1;
    char *argv[] = {name, nullptr};
    QTemporaryDir config;
    if (!config.isValid())
        return 1;
#ifdef Q_OS_LINUX
    const auto dataHome = config.filePath("share");
    qputenv("XDG_DATA_HOME", QFile::encodeName(dataHome));
#endif
    QApplication app(argc, argv);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, config.path());
    Translations translations;
    app.setQuitOnLastWindowClosed(false);
    try {
#ifdef Q_OS_LINUX
        checkLinuxPluginFolders(translations, QDir(dataHome));
#endif
        checkPluginInstallation(translations, QFileInfo(QString::fromUtf8(longExample)).path(), QDir(QString::fromUtf8(pluginPackages)));
        checkPlugins(translations, QString::fromUtf8(pluginPackages), QFileInfo(QString::fromUtf8(longExample)).path());
        Editor window(translations);
        window.show();
        tick(10);
        const bool zh = fastmark_uses_chinese();
        require(window.windowTitle().startsWith(zh ? "未命名" : "Untitled"), "localized window title");
        requireActionText(window.findChild<QAction *>("mode1"), zh ? "双栏" : "Split View");
        checkPreviewReactivation();
        checkFormulaLayouts();
        checkStretchyDelimiters();
        checkFormulaExamples(QFileInfo(QString::fromUtf8(longExample)).dir().filePath("公式排版对照.md"));
        checkQuotesAndTasks();
        QTemporaryDir dir;
        require(dir.isValid(), "temporary directory");
        bool localizedError = false;
        QTimer::singleShot(0, [&] {
            if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                localizedError = prompt->text().startsWith(zh ? "找不到文件或目录。" : "File or directory not found.");
#ifndef Q_OS_MACOS // QMessageBox ignores window titles on macOS.
                localizedError = localizedError && prompt->windowTitle() == (zh ? "无法打开文件" : "Cannot Open File");
#endif
                prompt->accept();
            }
        });
        window.openPath(dir.filePath("missing.md"));
        require(localizedError, "localized file error");
        require(window.source->isVisible() && window.findChild<QAction *>("mode1")->isChecked(),
                "failed open changed blank document mode");
        const auto path = dir.filePath("notes.md");
        QByteArray text = "# Field notes\n\n$x^2$\n\n- [x] item\n\n|a|b|\n|-|-|\n|1|2|\n\n![icon](sample.svg)\n\n";
        for (int i = 0; i < 1000; ++i)
            text += QString("第 %1 段，积分 $\\int_0^{%1} x^2\\,dx$。\n\n").arg(i).toUtf8();
        writeFile(path, text);
        writeFile(
            dir.filePath("sample.svg"),
            R"(<svg xmlns="http://www.w3.org/2000/svg" width="12" height="12"><circle cx="6" cy="6" r="5"/></svg>)");
        require(!window.source->document()->isModified(), "empty window started with unsaved changes");
        window.openPath(path);
        auto *view = window.preview;
        require(!window.source->isVisible() && view->isVisible() && window.findChild<QAction *>("mode2")->isChecked(),
                "opened file did not start in preview");
        window.findChild<QAction *>("mode1")->trigger();
        until([&] { return PreviewProbe::current(view) && PreviewProbe::block(view, 4); });
        require(PreviewProbe::count(view) == 1005, "missing top-level blocks");
        auto hasImage = [](QTextDocument *doc, const QString &alt) {
            for (auto block = doc->begin(); block.isValid(); block = block.next()) {
                for (auto it = block.begin(); !it.atEnd(); ++it) {
                    auto fmt = it.fragment().charFormat();
                    if (fmt.isImageFormat() && fmt.property(QTextFormat::ImageAltText).toString() == alt &&
                        !doc->resource(QTextDocument::ImageResource, QUrl(fmt.toImageFormat().name()))
                             .value<QImage>()
                             .isNull())
                        return true;
                }
            }
            return false;
        };
        require(hasImage(PreviewProbe::block(view, 1), "x^2"), "inline equation not drawn");
        require(hasImage(PreviewProbe::block(view, 4), "icon"), "local image not drawn");
        auto *tableDoc = PreviewProbe::block(view, 3);
        auto *table = qobject_cast<QTextTable *>(tableDoc->rootFrame()->childFrames().value(0));
        require(table && table->rows() == 2 && table->columns() == 2, "table structure");
        require(PreviewProbe::cached(view) < 96, "offscreen layout not bounded");
        {
            QString source = QStringLiteral("$$\\frac{1}{1+\\sqrt{2}}$$");
            Preview v([&] { return source; }, nullptr);
            v.show();
            until([&] { return PreviewProbe::block(&v, 0); });
            require(hasImage(PreviewProbe::block(&v, 0), QStringLiteral("\\frac{1}{1+\\sqrt{2}}")),
                    "nested display math");
            const QString shorthand =
                QStringLiteral(R"(\tfrac12 + \mathbb R + \mathsf T + \boldsymbol\gamma + a\pmod{n^{2}})");
            source = "$" + shorthand + "$";
            v.edited();
            until([&] {
                auto *doc = PreviewProbe::block(&v, 0);
                return doc && hasImage(doc, shorthand);
            });
            source = QStringLiteral("![local](/etc/passwd) ![remote](https://example.invalid/image.png)");
            v.edited();
            until([&] { return PreviewProbe::current(&v); });
            v.repaint();
            until([&] { return PreviewProbe::block(&v, 0); });
            require(PreviewProbe::block(&v, 0)->toPlainText() == "local remote", "blocked image alt text");
        }
        auto *first = PreviewProbe::block(view, 0);
        auto cursor = window.source->textCursor();
        cursor.movePosition(QTextCursor::End);
        cursor.insertText("\nlast edit");
        until([&] { return PreviewProbe::current(view); });
        require(first == PreviewProbe::block(view, 0), "unchanged layout replaced");
        auto *scroll = view->verticalScrollBar();
        for (int i = 0; i < 30; ++i) {
            scroll->setValue(scroll->value() + 97);
            tick(17);
            require(PreviewProbe::cached(view) > 0, "empty viewport");
        }
        const auto shots = qEnvironmentVariable("FASTMARK_TEST_SNAPSHOTS");
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            require(view->grab().save(shots + "/preview.png"), "capture preview");
        }
        auto bar = window.source->verticalScrollBar();
        require(window.source->firstLine() > 50, "preview scroll did not move the editor");
        const auto selection = window.source->textCursor();
        scroll->setValue(scroll->maximum());
        tick(50);
        require(bar->value() == bar->maximum(), "end sync");
        require(window.source->textCursor() == selection, "scroll moved selection");
        scroll->setValue(0);
        require(bar->value() == 0, "top sync");
        auto *sync = window.findChild<QAction *>("syncScroll");
        sync->setChecked(false);
        scroll->setValue(900);
        require(bar->value() == 0, "disabled sync moved source");
        sync->setChecked(true);
        require(scroll->value() == 0, "sync reactivation");
        bar->setValue(bar->maximum() * 0.6);
        require(scroll->value() > scroll->maximum() * 0.4, "source scroll did not move preview");
        window.setMode(0);
        require(!view->isVisible() && window.source->isVisible(), "editor-only mode");
        cursor.insertText(" hidden edit\u00a0✓");
        window.setMode(1);
        until([&] { return PreviewProbe::current(view); });
        require(window.save(), "save file");
        QFile saved(path);
        require(saved.open(QIODevice::ReadOnly), "read saved file");
        require(saved.readAll().endsWith("last edit hidden edit\xc2\xa0✓"), "UTF-8 round trip");
        window.findChild<QAction *>("mode2")->trigger();
        require(!window.source->isVisible() && view->isVisible(), "preview-only mode");
        scroll->setValue(0);
        window.setMode(1);
        tick(100);
        require(bar->value() == 0, "return from preview lost reading position");
        require(view->isVisible() && window.source->isVisible(), "split mode");
        window.setMode(2);
        const auto other = dir.filePath("第二份 笔记 #1.md");
        writeFile(other, "# New page");
        const auto url = QUrl::fromLocalFile(other);
        require(!dropFiles(view, {url, QUrl::fromLocalFile(path)}), "multiple documents accepted");
        require(!dropFiles(view, {QUrl::fromLocalFile(dir.path())}), "directory accepted");
        require(dropFiles(view, {url}), "file drop on preview rejected");
        until([&] {
            auto *doc = PreviewProbe::block(view, 0);
            return doc && doc->toPlainText() == "New page" && !scroll->value();
        });
        const auto third = dir.filePath("third.md");
        writeFile(third, "# Third page");
        require(dropFiles(view, {QUrl::fromLocalFile(third)}), "consecutive preview drop rejected");
        until([&] {
            auto *doc = PreviewProbe::block(view, 0);
            return doc && doc->toPlainText() == "Third page" && !scroll->value();
        });
        window.setMode(1);
        window.source->insertPlainText("draft ");
        auto example = QUrl::fromLocalFile(QString::fromUtf8(longExample));
        require(dropFiles(window.source->viewport(), {example}), "file drop on editor rejected");
        bool localizedSaveButton = false;
        QTimer::singleShot(0, [&] {
            if (auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                localizedSaveButton = prompt->button(QMessageBox::Save)->text().contains(zh ? "保存" : "Save");
                prompt->done(QMessageBox::Cancel);
            }
        });
        tick(100);
        require(localizedSaveButton, "localized standard save button");
        require(window.source->markdownText() == "draft # Third page" && window.isWindowModified(),
                "cancelled drop replaced the draft");
        checkLanguageSettings(window, zh);
        require(window.save(), "save draft");
        require(dropFiles(window.source->viewport(), {example}), "long document drop rejected");
        until([&] {
            return PreviewProbe::current(view) && PreviewProbe::count(view) > 10000 &&
                   PreviewProbe::block(view, 0);
        });
        require(!window.source->isVisible() && window.findChild<QAction *>("mode2")->isChecked(),
                "dropped file did not open in preview");
        window.setMode(1);
        const int middle = window.source->document()->find("LM-MIDDLE").blockNumber();
        PreviewProbe::jump(view, PreviewProbe::atLine(view, middle), 0);
        tick(100);
        require(middle > 30000 && qAbs(window.source->firstLine() - middle) < 4, "middle checkpoint");
        const int tall = window.source->document()->find("采样 001 的归一化权重").blockNumber();
        PreviewProbe::jump(view, PreviewProbe::atLine(view, tall), 0.45);
        tick(100);
        require(qAbs(window.source->firstLine() - tall - 0.45) < 0.08, "soft-wrap scroll position");
        bar->setValue(bar->value() + 5);
        tick(100);
        require(qAbs(PreviewProbe::fraction(view) - (window.source->firstLine() - tall)) < 0.02,
                "reverse soft-wrap scroll");
        auto endCursor = window.source->textCursor();
        endCursor.movePosition(QTextCursor::End);
        window.source->setTextCursor(endCursor);
        const int sourceEnd = bar->value();
        tick(100);
        require(scroll->value() == scroll->maximum() && bar->value() == sourceEnd, "bottom alignment");
        return 0;
    } catch (const std::exception &err) {
        std::fprintf(stderr, "%s\n", err.what());
        return 1;
    }
}
