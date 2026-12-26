// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Check placement and fallback rules without starting a compositor.
 */
#include "geometry.h"
#include "draggeometry.h"
#include <cassert>

/**
 * @brief Verify placement on offset monitors and the shared edges of fallback thirds.
 * @pre No arguments. Uses fixed logical coordinates with assertions enabled.
 * @return Zero if all checks pass. A failed assertion aborts the test and
 *         identifies the expression that failed.
 */
int main()
{
    using TileFullscreen::confinedRect;
    const QRectF monitor(1920, 354, 5120, 1440);
    const QRectF left(1920, 354, 1506, 1440);
    const QRectF center(3426, 354, 2200, 1440);
    assert(confinedRect(monitor, left, {}, 0) == left);
    assert(confinedRect(monitor, center, left, 0) == center);
    assert(confinedRect(monitor, monitor, left, 0) == left);
    assert(confinedRect(monitor, {-1000, 0, 200, 200}, left, 0) == left);
    assert(confinedRect(monitor, {6900, 400, 800, 1600}, {}, 0)
           == QRectF(6240, 354, 800, 1440));
    assert(confinedRect({-1920, 0, 1920, 1080}, {}, {}, -100)
           == QRectF(-640, 0, 640, 1080));

    const QRectF other(-1920, 0, 1920, 1080);
    const QRectF half(1920, 354, 2560, 1440);
    assert(TileFullscreen::project(half, monitor, other) == QRectF(-1920, 0, 960, 1080));
    assert(TileFullscreen::project(half, monitor, monitor) == half);
    assert(TileFullscreen::project(half, {}, monitor).isEmpty());
    assert(TileFullscreen::project({-960, 0, 960, 1080}, other, monitor)
           == QRectF(4480, 354, 2560, 1440));

    const auto first = confinedRect(monitor, {}, {}, 1920);
    const auto middle = confinedRect(monitor, {}, {}, 4480);
    const auto last = confinedRect(monitor, {}, {}, 7039);
    assert(first.left() == monitor.left() && last.right() == monitor.right());
    assert(first.right() == middle.left() && middle.right() == last.left());

    using TileFullscreen::resizeEdges;
    using TileFullscreen::dragFrame;
    const QRectF frame(-1500, 100, 900, 600);
    using TileFullscreen::movedFrame;
    assert(movedFrame(frame, {115, -36}) == frame.translated(115, -36));
    assert(movedFrame(frame, {1350, 0}) == QRectF(-150, 100, 900, 600));
    assert(movedFrame(frame, {1750, 250}) == QRectF(250, 350, 900, 600));
    // Full-height tile moving to a shorter laptop and a portrait display.
    assert(movedFrame(left, {-1800, 360}) == QRectF(120, 714, 1506, 1440));
    assert(movedFrame(left, {5010, -250}) == QRectF(6930, 104, 1506, 1440));
    assert(movedFrame({}, {20, 10}).isEmpty());
    const auto fractional = frame.translated(0.25, 0.5);
    assert(movedFrame(fractional, {2.6, -4.2}) == fractional.translated(3, -4));
    const QSizeF minimum(160, 100), maximum(4000, 3000);
    const QRectF portrait(7040, 0, 1080, 1920);
    const auto overhang = movedFrame(left, {5140, -250});
    assert(dragFrame(overhang, portrait.united(overhang), Qt::LeftEdge, {500, 0}, minimum, maximum)
           == overhang.adjusted(500, 0, 0, 0));
    assert(!resizeEdges(frame, frame.center()));
    assert(!resizeEdges(frame, {-600, 300}));
    assert(!resizeEdges(frame, {-1501, 100}));
    assert(resizeEdges(frame, {-1498, 102}) == (Qt::LeftEdge | Qt::TopEdge));
    for (Qt::Edge horizontal : {Qt::LeftEdge, Qt::RightEdge}) {
        for (Qt::Edge vertical : {Qt::TopEdge, Qt::BottomEdge}) {
            const int dx = horizontal == Qt::LeftEdge ? -1 : 1;
            const int dy = vertical == Qt::TopEdge ? -1 : 1;
            const QPointF grip = frame.center() + QPointF(448 * dx, 298 * dy);
            assert(resizeEdges(frame, grip) == (horizontal | vertical));
            assert(resizeEdges(frame, {grip.x(), frame.center().y()}) == horizontal);
            assert(resizeEdges(frame, {frame.center().x(), grip.y()}) == vertical);
            const auto larger = dragFrame(frame, other, horizontal | vertical,
                                          {dx * 75.0, dy * 25.0}, minimum, maximum);
            assert(larger.size() == QSizeF(975, 625));
            assert(larger.center() == frame.center() + QPointF(dx * 37.5, dy * 12.5));
            const auto smaller = dragFrame(frame, other, horizontal | vertical,
                                           {-dx * 9999.0, -dy * 9999.0}, minimum, maximum);
            assert(smaller.size() == minimum);
            assert(frame.contains(smaller));
        }
    }
    assert(dragFrame(frame, other, Qt::RightEdge, {300, 90}, minimum, {920, 660}).width() == 920);
    assert(dragFrame(frame, other, Qt::TopEdge, {100, -500}, minimum, maximum).top() == 0);
    const auto widest = dragFrame(left, monitor, Qt::RightEdge, {8000, 0}, minimum, maximum * 2);
    assert(TileFullscreen::usable(widest, monitor) && monitor.contains(widest));
    assert(widest.height() == left.height() && widest.width() == monitor.width() - 1);
}
