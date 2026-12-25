// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Check placement and fallback rules without starting a compositor.
 */
#include "geometry.h"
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
}
