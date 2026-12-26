// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Test the actual padlock pixels and frame-relative layout without a display.
 */
#include "lockindicator.h"
#include <cassert>

/**
 * @brief Inspect the high-resolution image and several logical tile sizes.
 * @return Zero when the badge is translucent, centered and within the frame.
 */
int main()
{
    using TileFullscreen::LockIndicator;
    const auto badge = LockIndicator::artwork(true);
    const auto open = LockIndicator::artwork(false);
    assert(badge.size() == QSize(288, 288));
    assert(badge.pixelColor(0, 0).alpha() == 0);
    const auto background = badge.pixelColor(30, 144);
    assert(background.alpha() > 0 && background.alpha() < 255);
    assert(badge.pixelColor(100, 160).lightness() > background.lightness());
    assert(badge.pixelColor(144, 162) == background);
    // The free end of the open shackle must have a visible gap above the body.
    assert(badge.pixelColor(61 * 3, 37 * 3).lightness() > background.lightness());
    assert(open.pixelColor(61 * 3, 37 * 3) == background);
    assert(open.pixelColor(35 * 3, 37 * 3) == badge.pixelColor(35 * 3, 37 * 3));
    for (const QSizeF frame : {QSizeF(800, 480), QSizeF(1099.5, 980), QSizeF(71, 45)}) {
        const QRectF tile(QPointF(), frame);
        const auto rect = LockIndicator::bounds(frame);
        assert(rect.center() == tile.center());
        assert(tile.contains(rect));
        assert(rect.width() == rect.height() && rect.width() <= 96);
    }
    return 0;
}
