#pragma once
#include "core.h"
#include "block.h"
#include <QAbstractScrollArea>
#include <QCache>
#include <QFutureWatcher>
#include <QTimer>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class FastmarkExtension;

using Parsed = std::shared_ptr<Rendered>;

class Preview final : public QAbstractScrollArea {
    Q_OBJECT
  public:
    Preview(std::function<QString()> source, QWidget *parent);
    void setDocument(const QString &path);
    void edited();
    void setActive(bool active);
    void follow(double sourceLine);
    void setScrollSync(bool enabled);
    void readScroll();
    void updateColors();
    void refreshPluginBlocks();
    void setRenderers(const QList<FastmarkExtension *> &next);

  signals:
    void scrolledToLine(double line);

  protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void scrollContentsBy(int, int) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void changeEvent(QEvent *) override;
    bool event(QEvent *) override;

  private:
    friend struct PreviewProbe;
    struct Entry {
        quint64 key;
        int height;
    };
    struct Anchor {
        int index;
        double fraction;
    };
    using Position = std::pair<int, int>;
    std::function<QString()> source;
    QFutureWatcher<Parsed> worker;
    QTimer debounce;
    Parsed shown;
    QList<FastmarkExtension *> renderers;
    bool refreshAfterParse = false;
    std::unique_ptr<BlockDocument> buildBlock(int index, bool textOnly);
    quint64 revision = 1, parsing = 0, displayed = 0, nextKey = 0;
    bool active = true, busy = false, sync = true, reset = true, pendingRead = false;
    QString directory;
    std::optional<double> pendingLine;
    std::vector<Entry> entries;
    std::vector<int> sums;
    QCache<quint64, BlockDocument> layouts{96};
    Position mark{-1, 0}, caret{-1, 0};
    QPoint pressed;
    QString pressedLink;
    int columnWidth() const;
    int left() const;
    int top(int index) const;
    int indexAt(int y) const;
    void rebuildSums();
    void updateHeight(int index, int height);
    Anchor anchor() const;
    void place(Anchor anchor);
    void invalidate();
    void launch();
    void finish();
    BlockDocument *layout(int index);
    Position hit(QPoint point, QString *link = nullptr);
    void openLink(const QString &link);
    void copySelection();
};
