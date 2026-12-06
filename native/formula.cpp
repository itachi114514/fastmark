#include "formula.h"
#include "formuladelimiters.h"
#include <QHash>
#include <QFontDatabase>
#include <QSet>
#include <QStringList>
#include <jkqtmathtext/jkqtmathtext.h>

namespace {
qsizetype commandEnd(const QString &s, qsizetype start) {
    qsizetype end = start + 1;
    while (end < s.size() && s[end].unicode() < 128 && s[end].isLetter())
        ++end;
    return end == start + 1 ? qMin(end + 1, s.size()) : end;
}

// A TeX argument is a balanced group, one control sequence, or one character.
qsizetype argumentEnd(const QString &s, qsizetype start) {
    if (start >= s.size() || s[start] == '}')
        return start;
    if (s[start] == '\\')
        return commandEnd(s, start);
    if (s[start] != '{')
        return start + 1 + (s[start].isHighSurrogate() && start + 1 < s.size() && s[start + 1].isLowSurrogate());
    int depth = 1;
    for (qsizetype i = start + 1; i < s.size(); ++i) {
        if (s[i] == '\\')
            i = commandEnd(s, i) - 1;
        else if (s[i] == '{')
            ++depth;
        else if (s[i] == '}' && !--depth)
            return i + 1;
    }
    return start;
}

qsizetype skipSpaces(const QString &s, qsizetype pos) {
    while (pos < s.size() && s[pos].isSpace())
        ++pos;
    return pos;
}

// Keep literal and text-mode contents out of the math adaptations.
qsizetype literalEnd(const QString &s, const QString &name, qsizetype pos) {
    if (name == "verb" && pos < s.size()) {
        if (s[pos] == '*' && pos + 1 < s.size())
            ++pos;
        const auto end = s.indexOf(s[pos], pos + 1);
        return end < 0 ? s.size() : end + 1;
    }
    static const QSet<QString> textGroups{"text", "mbox", "operatorname", "textrm", "textsf", "texttt",
                                          "textnormal", "textbf", "textmd", "textit", "textup", "textsc"};
    if (textGroups.contains(name)) {
        auto arg = skipSpaces(s, pos);
        if (arg < s.size() && s[arg] == '{')
            return argumentEnd(s, arg);
    }
    if (name == "begin") {
        for (const auto env : {u"{verbatim}", u"{verbatim*}", u"{lstlisting}"}) {
            if (QStringView(s).sliced(pos).startsWith(env)) {
                const QString close = QStringLiteral("\\end") + env;
                const auto end = s.indexOf(close, pos + QStringView(env).size());
                return end < 0 ? s.size() : end + close.size();
            }
        }
    }
    return pos;
}

// JKQTMathText's matrix environments default to left-aligned columns. Its
// array environment accepts an explicit alignment for each column.
QString alignedArrays(const QString &tex) {
    if (!tex.contains("matrix}") && !tex.contains("aligned}") && !tex.contains("gathered}"))
        return tex;
    static const QHash<QString, QPair<QString, QString>> delimiters{{"aligned", {"", ""}},
                                                                    {"gathered", {"", ""}},
                                                                    {"smallmatrix", {"{\\scriptstyle ", "}"}},
                                                                    {"matrix", {"", ""}},
                                                                    {"pmatrix", {"\\left(", "\\right)"}},
                                                                    {"bmatrix", {"\\left[", "\\right]"}},
                                                                    {"Bmatrix", {"\\left\\{", "\\right\\}"}},
                                                                    {"vmatrix", {"\\left|", "\\right|"}},
                                                                    {"Vmatrix", {"\\left\\|", "\\right\\|"}}};
    struct Environment {
        QString name;
        qsizetype header;
        int groupDepth;
        int column = 1, width = 1;
    };
    QList<Environment> stack;
    QStringList parts;
    qsizetype copied = 0;
    int groupDepth = 0;
    for (qsizetype i = 0; i < tex.size();) {
        const auto start = i++;
        if (tex[start] == '{')
            ++groupDepth;
        if (tex[start] == '}')
            --groupDepth;
        const bool atCell = !stack.isEmpty() && stack.last().groupDepth == groupDepth;
        if (tex[start] == '&' && atCell) {
            auto &env = stack.last();
            ++env.column;
            env.width = qMax(env.width, env.column);
        }
        if (tex[start] != '\\')
            continue;
        i = commandEnd(tex, start);
        const auto cmd = QStringView(tex).sliced(start + 1, i - start - 1);
        if (cmd == u"\\" && atCell)
            stack.last().column = 1;
        const auto literal = literalEnd(tex, cmd.toString(), i);
        if (literal != i) {
            i = literal;
            continue;
        }
        if ((cmd != u"begin" && cmd != u"end") || i >= tex.size() || tex[i] != '{')
            continue;
        const auto end = tex.indexOf('}', i + 1);
        if (end < 0)
            return tex;
        const QString name = tex.mid(i + 1, end - i - 1);
        i = end + 1;
        const auto delimiter = delimiters.constFind(name);
        if (cmd == u"begin") {
            stack.append({name, -1, groupDepth});
            if (delimiter == delimiters.cend() ||
                ((name == "aligned" || name == "gathered") && i < tex.size() && tex[i] == '['))
                continue;
            parts << tex.mid(copied, start - copied);
            stack.last().header = parts.size();
            parts << delimiter->first + "\\begin{array}{";
        } else {
            if (stack.isEmpty() || stack.last().name != name)
                return tex;
            const auto env = stack.takeLast();
            if (env.header < 0)
                continue;
            const auto columns = name == "aligned" ? QStringLiteral("rl").repeated((env.width + 1) / 2).left(env.width)
                                                   : QString(env.width, 'c');
            parts[env.header] += columns + "}";
            parts << tex.mid(copied, start - copied) << "\\end{array}" + delimiter->second;
        }
        copied = i;
    }
    if (parts.isEmpty() || !stack.isEmpty())
        return tex;
    parts << tex.mid(copied);
    return parts.join(QString());
}

// Register the embedded faces once, on first use by the preview.
bool useMathFonts(JKQTMathText &math) {
    static const bool available = [] {
        for (const auto face : {"Regular", "Italic", "Bold", "BoldItalic", "Display", "CalligraphicRegular",
                                "CalligraphicBold", "Script", "FrakturRegular", "FrakturBold", "Variants"}) {
            if (QFontDatabase::addApplicationFont(QStringLiteral(":/fastmark/math/%1.ttf").arg(face)) < 0)
                return false;
        }
        return true;
    }();
    if (available && math.getFontMathRoman() != "Fastmark Math") {
        // Keep the native math family available for symbols outside the TeX faces.
        math.setFallbackFontSymbols(math.getFontMathRoman(), math.getFontEncodingMathRoman());
        math.setFontMathRoman("Fastmark Math", MTFEUnicode);
        math.setFontCaligraphic("Fastmark Calligraphic", MTFEUnicode);
        math.setFontScript("Fastmark Script", MTFEUnicode);
        math.setFontFraktur("Fastmark Fraktur", MTFEUnicode);
    }
    return available;
}

QString mathLayout(QString s, bool display, bool embeddedFonts) {
    static const QHash<QString, QChar> displayGlyphs{
        {"sum", u'∑'}, {"prod", u'∏'}, {"coprod", u'∐'}, {"int", u'∫'}, {"iint", u'∬'}, {"iiint", u'∭'},
        {"oint", u'∮'}, {"bigcup", u'⋃'}, {"bigcap", u'⋂'}, {"bigvee", u'⋁'}, {"bigwedge", u'⋀'},
        {"bigoplus", u'⨁'}, {"bigotimes", u'⨂'}, {"biguplus", u'⨄'}, {"bigodot", u'⨀'}, {"bigsqcup", u'⨆'}};

    static const QSet<QString> integrals{"int", "iint", "iiint", "iiiint", "oint", "oiint", "oiiint"};
    static const QSet<QString> namedLimits{"lim", "limsup", "liminf", "max", "min", "sup", "inf"};
    // The embedded TeX italic faces store dotless math i and j in private slots.
    static const QHash<QString, QString> symbolForms{
        {"imath", QStringLiteral("\\mathit{\uE131}")}, {"jmath", QStringLiteral("\\mathit{\uE237}")},
        {"prime", "\\mathrm{′}"}, {"emptyset", "\\mathrm{∅}"}, {"varnothing", "\\userfont{Fastmark Variants}{\\textup{∅}}"},
        {"nexists", "\\userfont{Fastmark Variants}{\\textup{∄}}"}, {"complement", "\\userfont{Fastmark Variants}{\\textup{∁}}"}};
    static const QHash<QString, QString> aliases{
        {"land", "\\wedge"}, {"lor", "\\vee"},
        {"lVert", "\\|"},  {"rVert", "\\|"},  {"Vert", "\\|"}, {"lvert", "|"},  {"rvert", "|"},  {"vert", "|"},
        {"lbrace", "\\{"}, {"rbrace", "\\}"}, {"lbrack", "["}, {"rbrack", "]"}, {"lparen", "("}, {"rparen", ")"}};
    // The native parser requires matching delimiter types. Nest two
    // one-sided pairs to preserve the heights of asymmetric delimiters.
    static const QHash<QString, QString> closing{{"(", ")"},
                                                 {"[", "]"},
                                                 {"\\{", "\\}"},
                                                 {"|", "|"},
                                                 {"\\|", "\\|"},
                                                 {"\\langle", "\\rangle"},
                                                 {"\\lfloor", "\\rfloor"},
                                                 {"\\lceil", "\\rceil"},
                                                 {"<", ">"},
                                                 {"\\ulcorner", "\\urcorner"},
                                                 {"\\llcorner", "\\lrcorner"}};
    struct Delimiter {
        QString symbol;
        qsizetype after;
    };
    enum Scope { Group, RootIndex, Cells };
    struct MathStyle {
        bool display;
        Scope scope = Group;
        bool cellDisplay = false;
        unsigned smallArguments = 0; // low bit first, one bit per upcoming group
    };
    bool scriptArgument = false;
    QList<Delimiter> delimiters;
    QList<MathStyle> styles{{display}};
    for (qsizetype i = 0; i < s.size();) {
        const auto start = i++;
        if (s[start].isSpace())
            continue;
        auto &style = styles.last();
        if (s[start] == '{') {
            const bool childDisplay = style.display && !scriptArgument && !(style.smallArguments & 1);
            style.smallArguments >>= 1;
            styles.append(MathStyle{childDisplay});
        } else if (styles.size() > 1 && ((s[start] == '}' && style.scope == Group) ||
                                         (s[start] == ']' && style.scope == RootIndex))) {
            styles.removeLast();
        } else if (s[start] == '&' && style.scope == Cells) {
            style.display = style.cellDisplay;
        }
        const bool displayStyle = styles.last().display && !scriptArgument;
        scriptArgument = s[start] == '_' || s[start] == '^';
        QString name;
        const bool command = s[start] == '\\';
        if (command) {
            i = commandEnd(s, start);
            name = s.mid(start + 1, i - start - 1);
        } else {
            if (s[start] < u'∏' || s[start] > u'⨆')
                continue;
            name = displayGlyphs.key(s[start]);
            if (name.isEmpty())
                continue;
        }
        const auto literal = literalEnd(s, name, i);
        if (literal != i) {
            i = literal;
            continue;
        }
        const auto next = skipSpaces(s, i);
        if ((name == "begin" || name == "end") && next < s.size() && s[next] == '{') {
            const auto end = s.indexOf('}', next + 1);
            if (end < 0)
                continue;
            const auto env = s.mid(next + 1, end - next - 1);
            const bool displayCells = env == "aligned" || env == "gathered";
            if (displayCells || env.endsWith("matrix") || env == "cases" || env == "array") {
                if (name == "begin")
                    styles.append({displayCells, Cells, displayCells});
                else if (styles.last().scope == Cells)
                    styles.removeLast();
                i = end + 1;
                continue;
            }
        }
        if (name == "\\" && styles.last().scope == Cells)
            styles.last().display = styles.last().cellDisplay;
        if (name == "sqrt" && next < s.size() && s[next] == '[') {
            styles.append({false, RootIndex});
            i = next + 1;
            continue;
        }
        if (name == "frac" || name == "dfrac" || name == "tfrac" || name == "binom")
            styles.last().smallArguments = 3;
        else if (name == "overset" || name == "underset" || name == "underbrace" || name == "overbrace")
            styles.last().smallArguments = 2; // nativeArguments puts the annotation second
        else if (name == "substack")
            styles.last().smallArguments = 1;
        if (name == "displaystyle")
            styles.last().display = true;
        else if (name == "textstyle" || name == "scriptstyle" || name == "scriptscriptstyle")
            styles.last().display = false;
        const auto replacement = embeddedFonts && symbolForms.contains(name) ? symbolForms.value(name) : aliases.value(name);
        if (!replacement.isEmpty()) {
            s.replace(start, i - start, replacement);
            i = start + replacement.size();
            continue;
        }
        const auto glyph = displayGlyphs.constFind(name);
        if (glyph != displayGlyphs.cend() || integrals.contains(name) || namedLimits.contains(name)) {
            QString op = "\\" + name;
            if (embeddedFonts && displayStyle && glyph != displayGlyphs.cend())
                op = QStringLiteral("\\userfont{Fastmark Display}{\\textup{%1}}").arg(*glyph);
            if (next < s.size() && (s[next] == '_' || s[next] == '^'))
                op += !displayStyle || integrals.contains(name) ? "\\nolimits" : "\\limits";
            else if (!command && next == i && next < s.size() && s[next].isLetter())
                op += ' ';
            s.replace(start, i - start, op);
            i = start + op.size();
            continue;
        }
        if (next == s.size())
            continue;
        if (name == "left" || name == "right" || name == "middle") {
            auto end = s[next] == '\\' ? commandEnd(s, next) : next + 1;
            auto symbol = s.mid(next, end - next);
            if (symbol.startsWith('\\')) {
                const auto alias = aliases.constFind(symbol.mid(1));
                if (alias != aliases.cend()) {
                    symbol = *alias;
                    s.replace(next, end - next, symbol);
                    end = next + symbol.size();
                }
            }
            if (name == "middle") {
                if (!delimiters.isEmpty() && (symbol == "|" || symbol == "\\|" || symbol == "‖" || symbol == "∣" || symbol == "∥")) {
                    const bool single = symbol == "|" || symbol == "∣";
                    const QString mark = single ? QStringLiteral("\\userfont{FastmarkMiddleSingle}{|}")
                                                : QStringLiteral("\\userfont{FastmarkMiddleDouble}{\\|}");
                    s.replace(start, end - start, mark);
                    i = start + mark.size();
                    continue;
                }
                // JKQTMathText supports explicit sizes for interior separators.
                const QString middle = "\\bigm";
                s.replace(start, i - start, middle);
                i = end + middle.size() - name.size() - 1;
            } else if (name == "left") {
                if (symbol != "." && !closing.contains(symbol)) {
                    // Preserve unsupported growing symbols at their natural size.
                    s.insert(next, '.');
                    ++end;
                    symbol = ".";
                }
                delimiters.append({symbol, end});
                i = end;
            } else if (!delimiters.isEmpty()) {
                const auto open = delimiters.takeLast();
                if (symbol != "." && closing.key(symbol).isEmpty()) {
                    const auto replacement = symbol + "\\right.";
                    s.replace(start, end - start, replacement);
                    end = start + replacement.size();
                    symbol = ".";
                }
                i = end;
                if (open.symbol != "." && symbol != "." && closing.contains(open.symbol) &&
                    closing.value(open.symbol) != symbol) {
                    const QString inner = "\\left.", outer = "\\right.";
                    s.insert(end, outer);
                    s.insert(open.after, inner);
                    i += inner.size() + outer.size();
                }
            }
        }
    }
    return s;
}

// TeX puts a run of apostrophes and any following exponent in one superscript.
QString primeScripts(const QString &s) {
    QString out;
    qsizetype copied = 0;
    for (qsizetype i = 0; i < s.size();) {
        const auto start = i++;
        if (s[start] == '\\') {
            i = commandEnd(s, start);
            i = literalEnd(s, s.mid(start + 1, i - start - 1), i);
            continue;
        }
        if (s[start] != '\'')
            continue;
        while (i < s.size() && s[i] == '\'')
            ++i;
        out += QStringView(s).sliced(copied, start - copied);
        out += QStringLiteral("^{\\mathrm{") + QString(i - start, u'′') + "}";
        if (i < s.size() && s[i] == '^') {
            const auto arg = skipSpaces(s, i + 1);
            if (arg < s.size() && s[arg] == '{') {
                copied = i = arg + 1; // keep processing primes inside the explicit exponent
                continue;
            }
            auto end = argumentEnd(s, arg);
            if (arg < end && s[arg] == '\\')
                end = literalEnd(s, s.mid(arg + 1, end - arg - 1), end);
            if (end > arg) {
                out += QStringView(s).sliced(arg, end - arg);
                i = end;
            }
        }
        out += '}';
        copied = i;
    }
    return copied ? out + QStringView(s).sliced(copied) : s;
}

// TeX permits single-token arguments. The native parser requires groups and
// takes the base before the annotation for its over/under instructions.
QString nativeArguments(QString s) {
    static const QSet<QString> unary{"mathbb",     "mathsf", "mathrm",    "mathbf",   "mathcal",   "mathit", "mathtt",
                                     "mathscr",    "mathfrak", "boldsymbol", "pmod",   "hat",       "bar",      "vec",       "dot",    "ddot",
                                     "widehat",    "tilde",  "widetilde", "overline", "underline", "sqrt"};
    static const QSet<QString> binary{"frac", "tfrac", "dfrac", "binom", "overset", "underset"};
    QList<qsizetype> commands;
    for (qsizetype i = 0; i < s.size();) {
        const auto start = i++;
        if (s[start] != '\\')
            continue;
        i = commandEnd(s, start);
        const auto name = s.mid(start + 1, i - start - 1);
        i = literalEnd(s, name, i);
        if (unary.contains(name) || binary.contains(name) || name == "overbrace" || name == "underbrace" ||
            name == "xrightarrow" || name == "xleftarrow" || name == "bmod")
            commands << start;
    }

    // Work from the inside out so inserted native instructions are never reinterpreted.
    const auto expansionBudget = s.size() * 4 + 128;
    for (auto it = commands.crbegin(); it != commands.crend(); ++it) {
        const auto start = *it, i = commandEnd(s, start);
        const auto name = s.mid(start + 1, i - start - 1);
        if (name == "bmod") {
            s.replace(start, i - start, "\\;\\mathrm{mod}\\;");
            continue;
        }
        const bool brace = name == "overbrace" || name == "underbrace";
        const bool arrow = name == "xrightarrow" || name == "xleftarrow";
        qsizetype end = skipSpaces(s, i);
        QString below;
        if ((arrow || name == "sqrt") && end < s.size() && s[end] == '[') {
            const auto open = end++;
            while (end < s.size() && s[end] != ']') {
                const auto next = argumentEnd(s, end);
                if (next == end)
                    break;
                end = next;
            }
            if (end >= s.size() || s[end] != ']')
                continue;
            below = s.mid(open + 1, end - open - 1);
            ++end;
        }
        const auto argsStart = end;
        QStringList args;
        const int count = binary.contains(name) || brace ? 2 : 1;
        for (int n = 0; n < count; ++n) {
            auto token = skipSpaces(s, end);
            if (brace && n == 1) {
                if (token == s.size() || s[token] != (name == "overbrace" ? '^' : '_')) {
                    args << "{}";
                    break;
                }
                token = skipSpaces(s, token + 1);
            }
            const auto next = argumentEnd(s, token);
            if (next == token)
                break;
            const auto arg = s.mid(token, next - token);
            args << (s[token] == '{' ? arg : "{" + arg + "}");
            end = next;
        }
        if (args.size() != count)
            continue;
        QString replacement;
        if (name == "boldsymbol")
            replacement = "\\mathbfit" + args.first();
        else if (name == "pmod")
            replacement = "\\;(\\mathrm{mod}\\;" + args.first() + ")";
        else if (name == "overset" || name == "underset")
            replacement = "\\" + name + args[1] + args[0];
        else if (arrow) {
            const bool right = name == "xrightarrow";
            QString shaft = right ? "\\longrightarrow" : "\\longleftarrow";
            // A horizontal phantom measures both labels without drawing them.
            // Bound expansion for arrows whose labels contain other arrows.
            if (s.size() + args[0].size() + below.size() + 96 <= expansionBudget) {
                const auto labels = below.isEmpty() ? args[0] : "\\substack{" + args[0] + "\\\\" + below + "}";
                shaft = QString(right ? "\\overrightarrow" : "\\overleftarrow") + "{\\hphantom{\\;\\;{\\scriptstyle " +
                        labels + "}\\;\\;}}";
            }
            replacement = "{" + shaft + "\\limits^" + args[0];
            if (!below.isEmpty())
                replacement += "_{" + below + "}";
            replacement += "}";
        } else {
            replacement = s.mid(start, argsStart - start).trimmed() + args.join(QString());
        }
        // A function used as an unbraced exponent must stay together with its arguments.
        auto before = start;
        while (before > 0 && s[before - 1].isSpace())
            --before;
        if (before >= 2 && s[before - 1] == '^' && s[before - 2] == '\'')
            replacement = "{" + replacement + "}";
        if (QStringView(s).sliced(start, end - start) != replacement)
            s.replace(start, end - start, replacement);
    }
    return s;
}
} // namespace

bool parseFormula(JKQTMathText &math, const QString &source, bool display) {
    const QString prefix = display ? "$" : "$\\textstyle ";
    // Give horizontal braces enough depth for the central cusp at preview sizes.
    math.setUnderbraceBraceSizeXFactor(1.0);
    const bool fonts = useMathFonts(math);
    auto tex = source.trimmed();
    if (tex.contains('\\'))
        tex = nativeArguments(tex);
    if (tex.contains('\''))
        tex = primeScripts(tex);
    tex = alignedArrays(mathLayout(tex, display, fonts));
    if (!math.parse(prefix + tex + "$") || !math.getErrorList().isEmpty())
        return false;
    if (source.contains("\\middle") || source.contains("\\overbrace") || source.contains("\\underbrace"))
        layoutFormulaDelimiters(math);
    return true;
}
