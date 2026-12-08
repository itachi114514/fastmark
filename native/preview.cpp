#include "preview.h"
#include "fastmarkplugin.h"
#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextCursor>
#include <QTextDocumentFragment>
#include <QtConcurrentRun>
#include <algorithm>
#include <bit>
#include <utility>

namespace {
constexpr int margin = 20;
constexpr int spacing = 12;
constexpr int estimate = 40;
} // namespace
Preview::Preview(std::function<QString()> source, QWidget *parent)
    : QAbstractScrollArea(parent), source(std::move(source)) {
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setMouseTracking(true);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    verticalScrollBar()->setSingleStep(38);
    debounce.setSingleShot(true);
    debounce.setInterval(28);
    connect(&debounce, &QTimer::timeout, this, &Preview::launch);
    connect(&worker, &QFutureWatcher<Parsed>::finished, this, &Preview::finish);
    debounce.start();
}

void Preview::setDocument(const QString &path) {
    shown.reset();
    layouts.clear();
    entries.clear();
    rebuildSums();
    mark = caret = {-1, 0};
    place({-1, 0});
    viewport()->update();
    directory = path.isEmpty() ? QString() : QFileInfo(path).canonicalPath();
    reset = true;
    pendingLine.reset();
    pendingRead = false;
    edited();
}

void Preview::edited() {
    ++revision;
    if (active)
        debounce.start();
}
void Preview::setActive(bool enabled) {
    active = enabled;
    if (enabled)
        launch();
    else
        debounce.stop();
}
void Preview::launch() {
    if (!active || busy || debounce.isActive() || displayed == revision)
        return;
    busy = true;
    parsing = revision;
    worker.setFuture(QtConcurrent::run([text = source(), retainSource = !renderers.empty()] {
        const auto utf8 = text.toUtf8();
        return Parsed(fastmark_render(utf8.constData(), utf8.size(), retainSource), fastmark_render_free);
    }));
}

void Preview::finish() {
    busy = false;
    if (parsing != revision || !active) {
        launch();
        return;
    }
    const auto next = worker.result();
    const int count = int(fastmark_block_count(next.get()));
    auto pos = anchor();
    size_t prefix = 0, suffix = 0;
    if (shown && !reset)
        fastmark_shared_edges(shown.get(), next.get(), &prefix, &suffix);
    const int oldEnd = int(entries.size() - suffix);
    const int newEnd = count - int(suffix);
    if (reset || oldEnd != int(prefix) || newEnd != int(prefix)) {
        for (int i = int(prefix); i < oldEnd; ++i)
            layouts.remove(entries[i].key);
        entries.erase(entries.begin() + prefix, entries.begin() + oldEnd);
        entries.insert(entries.begin() + prefix, newEnd - int(prefix), {0, estimate});
        for (int i = int(prefix); i < newEnd; ++i)
            entries[i].key = ++nextKey;
        rebuildSums();
        if (reset)
            pos = {-1, 0};
        else if (pos.index >= oldEnd)
            pos.index += newEnd - oldEnd;
        else if (pos.index >= int(prefix))
            pos = {int(prefix), 0};
        mark = caret = {-1, 0};
    }
    shown = next;
    displayed = parsing;
    reset = false;
    // A visible block may have used the fallback while its raw source was being parsed.
    if (std::exchange(refreshAfterParse, false))
        invalidate();
    place(pos);
    if (pendingLine) {
        const double line = *pendingLine;
        pendingLine.reset();
        follow(line);
    } else if (pendingRead)
        readScroll();
    pendingRead = false;
    viewport()->update();
}

int Preview::columnWidth() const { return qBound(1, viewport()->width() - 2 * margin, 800); }
int Preview::left() const { return (viewport()->width() - columnWidth()) / 2; }

// Fenwick prefix sums let lazy measurements shift all following blocks in O(log n).
void Preview::rebuildSums() {
    sums.assign(entries.size() + 1, 0);
    for (size_t i = 1; i < sums.size(); ++i) {
        sums[i] += entries[i - 1].height;
        const size_t parent = i + (i & -i);
        if (parent < sums.size())
            sums[parent] += sums[i];
    }
}
void Preview::updateHeight(int index, int height) {
    int delta = height - entries[index].height;
    if (!delta)
        return;
    entries[index].height = height;
    for (size_t i = index + 1; i < sums.size(); i += i & -i)
        sums[i] += delta;
}
int Preview::top(int index) const {
    int y = margin;
    for (int i = index; i > 0; i -= i & -i)
        y += sums[i];
    return y;
}
int Preview::indexAt(int y) const {
    int index = 0;
    y -= margin;
    for (unsigned bit = std::bit_floor(unsigned(entries.size())); bit; bit >>= 1) {
        const auto next = index + bit;
        if (next < sums.size() && sums[next] <= y) {
            index = int(next);
            y -= sums[next];
        }
    }
    return index;
}
Preview::Anchor Preview::anchor() const {
    auto *bar = verticalScrollBar();
    if (bar->value() < margin || entries.empty())
        return {-1, double(bar->value())};
    if (bar->value() == bar->maximum())
        return {int(entries.size()), 0};
    const int i = indexAt(bar->value());
    return {i, i < int(entries.size()) ? qMax(0., double(bar->value() - top(i)) / entries[i].height) : 0};
}
void Preview::place(Anchor pos) {
    auto *bar = verticalScrollBar();
    QSignalBlocker guard(bar);
    const int count = int(entries.size());
    bar->setPageStep(viewport()->height());
    bar->setRange(0, qMax(0, top(count) + margin - viewport()->height()));
    if (pos.index < 0)
        bar->setValue(qRound(pos.fraction));
    else if (pos.index >= count)
        bar->setValue(bar->maximum());
    else
        bar->setValue(top(pos.index) + qRound(pos.fraction * entries[pos.index].height));
}
BlockDocument *Preview::layout(int index) {
    const auto key = entries[index].key;
    if (auto *doc = layouts.object(key))
        return doc;
    auto doc = buildBlock(index, false);
    updateHeight(index, qCeil(doc->size().height()) + spacing);
    auto *result = doc.release();
    layouts.insert(key, result);
    return result;
}
std::unique_ptr<BlockDocument> Preview::buildBlock(int index, bool textOnly) {
    auto f = font();
    f.setPointSizeF(qMax(12., f.pointSizeF()));
    size_t len;
    if (!renderers.isEmpty()) {
        if (const auto *raw = fastmark_raw_block(shown.get(), index, &len)) {
            const auto markdown = QString::fromUtf8(reinterpret_cast<const char *>(raw), len);
            for (auto *renderer : renderers) {
                if (!renderer->acceptsBlock(markdown))
                    continue;
                const FastmarkBlockContext context{f, palette(), directory, columnWidth(), devicePixelRatioF(), textOnly};
                auto doc = std::make_unique<BlockDocument>();
                doc->setUndoRedoEnabled(false);
                doc->setDocumentMargin(0);
                doc->setDefaultFont(f);
                doc->setTextWidth(context.width);
                QTextCursor out(doc.get());
                renderer->renderBlock(markdown, out, context);
                return doc;
            }
        }
    }
    const auto *bytes = fastmark_block(shown.get(), index, &len);
    return layoutBlock({bytes, len}, {f, palette(), directory, columnWidth(), devicePixelRatioF(), textOnly});
}

void Preview::setRenderers(const QList<FastmarkExtension *> &next) {
    if (renderers == next)
        return;
    const bool changeParse = renderers.isEmpty() != next.isEmpty();
    renderers = next;
    refreshPluginBlocks();
    if (changeParse) {
        refreshAfterParse = true;
        edited();
    }
}
void Preview::refreshPluginBlocks() {
    mark = caret = {-1, 0};
    invalidate();
}

void Preview::invalidate() {
    const auto pos = anchor();
    layouts.clear();
    for (auto &entry : entries)
        entry.height = estimate;
    rebuildSums();
    place(pos);
    viewport()->update();
}
void Preview::updateColors() { invalidate(); }
void Preview::changeEvent(QEvent *e) {
    QAbstractScrollArea::changeEvent(e);
    if (e->type() == QEvent::FontChange || e->type() == QEvent::StyleChange)
        invalidate();
}
bool Preview::event(QEvent *e) {
    const bool result = QAbstractScrollArea::event(e);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    if (e->type() == QEvent::DevicePixelRatioChange)
        invalidate();
#endif
    return result;
}
void Preview::resizeEvent(QResizeEvent *e) {
    QAbstractScrollArea::resizeEvent(e);
    if (e->oldSize().width() != e->size().width())
        invalidate();
    else
        place(anchor());
}

void Preview::paintEvent(QPaintEvent *) {
    QPainter painter(viewport());
    painter.fillRect(viewport()->rect(), palette().base());
    if (entries.empty()) {
        painter.setPen(palette().placeholderText().color());
        painter.drawText(left(), margin + fontMetrics().ascent(), tr("Your preview will appear here"));
        return;
    }
    const auto pos = anchor();
    const int count = int(entries.size());
    // Measure toward the top when pinned to the end. Otherwise start at the
    // reading anchor, preserving its fractional offset as estimates are refined.
    if (pos.index == count) {
        int covered = margin;
        for (int i = count - 1; i >= 0 && covered < viewport()->height(); --i) {
            layout(i);
            covered += entries[i].height;
        }
    } else {
        const int first = qMax(0, pos.index);
        layout(first);
        int covered = pos.index < 0 ? entries[first].height : int(entries[first].height * (1 - pos.fraction));
        for (int i = first + 1; i < count && covered < viewport()->height() + margin; ++i) {
            layout(i);
            covered += entries[i].height;
        }
    }
    place(pos);
    const int y = verticalScrollBar()->value();
    for (int i = indexAt(y); i < count && top(i) < y + viewport()->height(); ++i) {
        auto *doc = layout(i);
        QAbstractTextDocumentLayout::PaintContext ctx;
        ctx.palette = palette();
        const auto [a, b] = std::minmax(mark, caret);
        if (a != b && i >= a.first && i <= b.first) {
            QAbstractTextDocumentLayout::Selection sel;
            sel.cursor = QTextCursor(doc);
            sel.cursor.setPosition(i == a.first ? a.second : 0);
            sel.cursor.setPosition(i == b.first ? b.second : doc->characterCount() - 1, QTextCursor::KeepAnchor);
            sel.format.setBackground(palette().highlight());
            sel.format.setForeground(palette().highlightedText());
            ctx.selections.append(sel);
        }
        painter.save();
        painter.translate(left(), top(i) - y);
        for (const auto &rule : doc->quoteRules)
            painter.fillRect(rule, ctx.palette.link());
        doc->documentLayout()->draw(&painter, ctx);
        painter.restore();
    }
}
void Preview::setScrollSync(bool enabled) {
    sync = enabled;
    pendingLine.reset();
    pendingRead = false;
}
void Preview::follow(double line) {
    if (!sync)
        return;
    if (!shown || displayed != revision) {
        pendingLine = line;
        return;
    }
    double fraction;
    int i = int(fastmark_block_at(shown.get(), line, &fraction));
    if (i < int(entries.size()))
        layout(i);
    place(line <= 0 ? Anchor{-1, 0} : Anchor{i, fraction});
    viewport()->update();
}
void Preview::readScroll() {
    if (!sync)
        return;
    if (!shown || displayed != revision) {
        pendingLine.reset();
        pendingRead = true;
        return;
    }
    const auto pos = anchor();
    emit scrolledToLine(pos.index < 0 ? 0 : fastmark_line_at(shown.get(), pos.index, pos.fraction));
}
void Preview::scrollContentsBy(int, int) {
    viewport()->update();
    readScroll();
}
Preview::Position Preview::hit(QPoint point, QString *link) {
    if (entries.empty())
        return {-1, 0};
    const int y = point.y() + verticalScrollBar()->value();
    const int i = qMin(indexAt(y), int(entries.size()) - 1);
    const QPointF local(point.x() - left(), y - top(i));
    auto *dl = layout(i)->documentLayout();
    if (link)
        *link = dl->anchorAt(local);
    return {i, qMax(0, dl->hitTest(local, Qt::FuzzyHit))};
}
void Preview::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton)
        return;
    pressed = e->pos();
    pressedLink.clear();
    mark = caret = hit(pressed, &pressedLink);
    viewport()->update();
}
void Preview::mouseMoveEvent(QMouseEvent *e) {
    QString link;
    auto pos = hit(e->pos(), &link);
    viewport()->setCursor(link.isEmpty() ? Qt::IBeamCursor : Qt::PointingHandCursor);
    if (e->buttons() & Qt::LeftButton) {
        caret = pos;
        if (!viewport()->rect().contains(e->pos()))
            verticalScrollBar()->setValue(verticalScrollBar()->value() + (e->pos().y() < 0 ? -38 : 38));
        viewport()->update();
    }
}
void Preview::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton)
        return;
    QString link;
    caret = hit(e->pos(), &link);
    if (!link.isEmpty() && link == pressedLink &&
        (pressed - e->pos()).manhattanLength() < QApplication::startDragDistance())
        openLink(link);
    viewport()->update();
}
void Preview::openLink(const QString &link) {
    const QUrl url(link);
    if (url.scheme() == "fastmark-note" && shown) {
        int i = int(fastmark_note(shown.get(), url.path().toUInt()));
        if (i < int(entries.size())) {
            layout(i);
            place({i, 0});
            viewport()->update();
            readScroll();
        }
    } else if (url.scheme() == "https" || url.scheme() == "http" || url.scheme() == "mailto")
        QDesktopServices::openUrl(url);
}
void Preview::copySelection() {
    const auto [a, b] = std::minmax(mark, caret);
    if (a.first < 0 || a == b)
        return;
    const auto pos = anchor();
    QStringList parts;
    for (int i = a.first; i <= b.first; ++i) {
        if (i != a.first && i != b.first) {
            parts << buildBlock(i, true)->toPlainText();
            continue;
        }
        auto *doc = layout(i);
        QTextCursor cursor(doc);
        cursor.setPosition(i == a.first ? a.second : 0);
        cursor.setPosition(i == b.first ? b.second : doc->characterCount() - 1, QTextCursor::KeepAnchor);
        QTextDocument selected;
        QTextCursor(&selected).insertFragment(cursor.selection());
        QTextCursor object(&selected);
        while (!(object = selected.find(QString(QChar::ObjectReplacementCharacter), object)).isNull()) {
            const auto fmt = object.charFormat();
            if (fmt.isImageFormat())
                object.insertText(fmt.property(QTextFormat::ImageAltText).toString());
        }
        parts << selected.toPlainText();
    }
    QApplication::clipboard()->setText(parts.join("\n\n"));
    place(pos);
}
void Preview::keyPressEvent(QKeyEvent *e) {
    if (e->matches(QKeySequence::Copy))
        copySelection();
    else if (e->matches(QKeySequence::SelectAll) && !entries.empty()) {
        mark = {0, 0};
        const int last = int(entries.size()) - 1;
        caret = {last, layout(last)->characterCount() - 1};
        viewport()->update();
    } else
        QAbstractScrollArea::keyPressEvent(e);
}
