// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Choose fullscreen frames in global logical pixels, including negative output origins.
 */
#pragma once

#include <QRectF>
#include <algorithm>

/// Geometry helpers and per-window fullscreen management for KWin.
namespace TileFullscreen
{
/**
 * @brief Check whether a saved frame can provide a smaller fullscreen area.
 *
 * @param[in] rect Candidate frame in global logical pixels.
 * @param[in] output Current monitor bounds in the same coordinate system.
 * @return True if the frame has positive dimensions, overlaps the output and
 *         is smaller in at least one dimension. Partial overlap is sufficient
 *         because confinedRect() clamps the result to the output.
 */
inline bool usable(const QRectF &rect, const QRectF &output)
{
    return rect.isValid() && output.intersects(rect)
        && (rect.width() < output.width() || rect.height() < output.height());
}

/**
 * @brief Preserve a frame's relative position when switching monitors.
 * @param[in] frame Last usable rectangle in logical coordinates.
 * @param[in] source Monitor containing that frame when it was recorded.
 * @param[in] destination Output receiving the fullscreen request.
 * @return Proportional frame on the destination or an empty rectangle for invalid input.
 */
inline QRectF project(const QRectF &frame, const QRectF &source, const QRectF &destination)
{
    if (!source.isValid() || !destination.isValid() || !usable(frame, source)) {
        return {};
    }
    if (source == destination) {
        return frame;
    }
    const qreal sx = destination.width() / source.width();
    const qreal sy = destination.height() / source.height();
    return {destination.x() + (frame.x() - source.x()) * sx,
            destination.y() + (frame.y() - source.y()) * sy,
            frame.width() * sx, frame.height() * sy};
}

/**
 * @brief Choose a fullscreen frame without moving the window to another monitor.
 *
 * Prefer KWin's restore frame, then the last usable windowed frame. Shrink
 * oversized dimensions before moving the frame inside the output. If neither
 * frame is usable, choose the horizontal third nearest the pointer.
 *
 * @param[in] output Valid monitor bounds in global logical pixels.
 * @param[in] restore KWin's pre-fullscreen frame, or an empty rectangle if unknown.
 * @param[in] previous Last usable frame observed outside fullscreen, possibly empty.
 * @param[in] pointerX Global pointer X coordinate, used only for the thirds fallback.
 * @return Target frame in global logical pixels. The inputs remain unchanged.
 */
inline QRectF confinedRect(const QRectF &output, const QRectF &restore,
                           const QRectF &previous, qreal pointerX)
{
    QRectF result = usable(restore, output) ? restore : previous;
    if (!usable(result, output)) {
        // Already-fullscreen clients may never have supplied a windowed frame.
        // Choose one third under the pointer, sharing rounded edges without gaps.
        /**
         * @brief Calculate one shared boundary for adjacent fallback regions.
         * @param[in] i Boundary index from 0 (left edge) to 3 (right edge).
         * @return Global X coordinate after rounding the offset from the output origin.
         */
        const auto edge = [&](int i) { return output.x() + qRound(output.width() * i / 3); };
        const int index = pointerX < edge(1) ? 0 : pointerX < edge(2) ? 1 : 2;
        return {edge(index), output.y(), edge(index + 1) - edge(index), output.height()};
    }

    result.setSize(result.size().boundedTo(output.size()));
    result.moveLeft(std::clamp(result.left(), output.left(), output.right() - result.width()));
    result.moveTop(std::clamp(result.top(), output.top(), output.bottom() - result.height()));
    return result;
}
}
