// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Hit testing, movement and resizing in logical screen coordinates.
 */
#pragma once

#include <QRectF>
#include <algorithm>
#include <cmath>

namespace TileFullscreen
{
/**
 * @brief Translate a fullscreen frame without changing its dimensions.
 * @param[in] start Committed frame captured at button press.
 * @param[in] offset Total pointer displacement since the press.
 * @return The original size translated in global coordinates. KWin already
 *         constrains the pointer to the desktop. Clamping the frame to any
 *         single output would break the grab at monitor boundaries.
 */
inline QRectF movedFrame(const QRectF &start, QPointF offset)
{
    if (!start.isValid()) {
        return start;
    }
    return start.translated(std::round(offset.x()), std::round(offset.y()));
}

/**
 * @brief Identify the thin grip just inside a window's frame.
 * @param[in] frame Committed fullscreen rectangle in global coordinates.
 * @param[in] point Global pointer position.
 * @return The closest edge on each axis within five logical pixels. The
 *         interior, adjacent windows and invalid frames have no grip.
 */
inline Qt::Edges resizeEdges(const QRectF &frame, const QPointF &point)
{
    if (!frame.contains(point) || point.x() >= frame.right() || point.y() >= frame.bottom()) {
        return {};
    }
    constexpr qreal grip = 5;
    Qt::Edges edges;
    if (std::min(point.x() - frame.left(), frame.right() - point.x()) < grip) {
        edges |= point.x() < frame.center().x() ? Qt::LeftEdge : Qt::RightEdge;
    }
    if (std::min(point.y() - frame.top(), frame.bottom() - point.y()) < grip) {
        edges |= point.y() < frame.center().y() ? Qt::TopEdge : Qt::BottomEdge;
    }
    return edges;
}

/**
 * @brief Compute a drag target from the press frame, never a late client reply.
 * @param[in] start Original frame, possibly spanning multiple outputs.
 * @param[in] area Bounds of the grip's monitor extended to include the starting frame.
 * @param[in] edges One edge or a pair of adjoining edges.
 * @param[in] offset Pointer displacement from the original press.
 * @param[in] minimum Client's minimum frame size.
 * @param[in] maximum Client's maximum frame size.
 * @return Bounded rectangle with opposite edges fixed. Existing small windows
 *         never jump to the preferred minimum. A smaller window cannot
 *         grow to cover the entire resize area.
 */
inline QRectF dragFrame(const QRectF &start, const QRectF &area, Qt::Edges edges,
                        QPointF offset, QSizeF minimum, QSizeF maximum)
{
    if (!start.isValid() || !area.contains(start) || !edges) {
        return start;
    }
    const bool left = edges.testFlag(Qt::LeftEdge);
    const bool top = edges.testFlag(Qt::TopEdge);
    const bool horizontal = left || edges.testFlag(Qt::RightEdge);
    const bool vertical = top || edges.testFlag(Qt::BottomEdge);
    const qreal roomX = left ? start.right() - area.left() : area.right() - start.left();
    const qreal roomY = top ? start.bottom() - area.top() : area.bottom() - start.top();
    // Always include the starting size, even for inconsistent client hints.
    minimum = minimum.expandedTo({96, 64}).boundedTo(start.size());
    maximum = maximum.boundedTo({roomX, roomY}).expandedTo(start.size());
    qreal width = start.width();
    qreal height = start.height();
    if (horizontal) {
        width = std::clamp(width + std::round(left ? -offset.x() : offset.x()),
                           minimum.width(), maximum.width());
    }
    if (vertical) {
        height = std::clamp(height + std::round(top ? -offset.y() : offset.y()),
                            minimum.height(), maximum.height());
    }
    if (width >= area.width() && height >= area.height()) {
        if (horizontal && start.width() < area.width()) {
            width = std::max(start.width(), area.width() - 1);
        } else {
            height = std::max(start.height(), area.height() - 1);
        }
    }
    return {left ? start.right() - width : start.left(), top ? start.bottom() - height : start.top(),
            width, height};
}
}
