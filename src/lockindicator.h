// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Short-lived lock feedback drawn inside a KWin window's scene.
 */
#pragma once

#include <scene/imageitem.h>
#include <scene/itemrenderer.h>
#include <scene/scene.h>

#include <QLoggingCategory>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QVariantAnimation>
#include <algorithm>
#include <memory>

namespace TileFullscreen
{
// Disabled in desktop sessions. The isolated Wayland test enables these
// lifecycle events without recording application identities or window titles.
Q_DECLARE_LOGGING_CATEGORY(indicatorLog)

/// One visual child of a window. No input surface or additional client is created.
class LockIndicator final
{
public:
    /**
     * @brief Prepare a reusable opacity animation. No input arguments.
     * @post No scene resources are held until show() receives a visible frame.
     */
    LockIndicator()
    {
        m_fade.setDuration(200);
        m_fade.setStartValue(1.0);
        m_fade.setEndValue(0.0);
        m_fade.setEasingCurve(QEasingCurve::InOutQuad);
        // Apply each interpolated opacity only to the badge, never the client.
        QObject::connect(&m_fade, &QVariantAnimation::valueChanged, &m_fade,
                         [this](const QVariant &value) { m_item->setOpacity(value.toReal()); });
        // Release the scene child and texture once completely transparent.
        QObject::connect(&m_fade, &QVariantAnimation::finished, &m_fade, [this] {
            m_item.reset();
            qCDebug(indicatorLog) << "Badge faded";
        });
    }

    /**
     * @brief Paint a translucent lock at three times its logical resolution.
     * @param[in] locked Close the shackle for confined fullscreen, open it otherwise.
     * @return Premultiplied image with a transparent exterior and a dark rounded inset.
     */
    static QImage artwork(bool locked)
    {
        QImage image(288, 288, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(3, 3);
        painter.setBrush(QColor(12, 17, 26, 183));
        painter.setPen(QPen(QColor(255, 255, 255, 38), 1));
        painter.drawRoundedRect(QRectF(1, 1, 94, 94), 24, 24);

        const QColor silver(245, 249, 255, 210);
        QPainterPath shackle;
        const qreal top = locked ? 22 : 14;
        shackle.moveTo(35, 41);
        shackle.lineTo(35, top + 13);
        shackle.arcTo(35, top, 26, 26, 180, -180);
        shackle.lineTo(61, locked ? 41 : 30);
        painter.setPen(QPen(silver, 5, Qt::SolidLine, Qt::FlatCap));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(shackle);

        QPainterPath body;
        body.addRoundedRect(QRectF(26, 41, 44, 33), 7, 7);
        QPainterPath keyhole;
        keyhole.addEllipse(QPointF(48, 54), 4, 4);
        keyhole.addRoundedRect(QRectF(46, 55, 4, 10), 2, 2);
        keyhole.setFillRule(Qt::WindingFill);
        painter.fillPath(body.subtracted(keyhole), silver);
        painter.end();
        return image;
    }

    /**
     * @brief Center a badge without overflowing a small window.
     * @param[in] frame Logical size of the committed window container.
     * @return Square in local coordinates, at most 96 logical pixels wide.
     */
    static QRectF bounds(const QSizeF &frame)
    {
        const qreal side = std::max(0.0, std::min({96.0, frame.width(), frame.height()}));
        return {(frame.width() - side) / 2, (frame.height() - side) / 2, side, side};
    }

    /**
     * @brief Confirm the selected fullscreen mode without creating an input surface.
     * @param[in] frame KWin's visual window container, or null during teardown.
     * @param[in] locked True for confinement, false for the entire monitor.
     * @post A renderer-specific child follows the frame for 800 ms, then fades.
     *       A missing scene leaves the window and compositor unchanged.
     */
    void show(KWin::Item *frame, bool locked)
    {
        hide();
        if (!frame || !frame->scene() || !frame->scene()->renderer() || frame->size().isEmpty()) {
            return;
        }
        m_item = frame->scene()->renderer()->createImageItem(frame);
        if (!m_item) {
            return;
        }
        m_item->setZ(1);
        m_item->setImage(artwork(locked));
        // Keep the badge centered on live resize without restarting its timer.
        const auto center = [this, frame] {
            const auto rect = bounds(frame->size());
            m_item->setSize(rect.size());
            m_item->setPosition(rect.topLeft());
        };
        center();
        QObject::connect(frame, &KWin::Item::sizeChanged, m_item.get(), center);
        // A new choice or a closed window destroys the image and cancels this callback.
        qCDebug(indicatorLog) << (locked ? "Lock shown" : "Unlock shown");
        QTimer::singleShot(800, Qt::PreciseTimer, m_item.get(), [this] {
            qCDebug(indicatorLog) << "Fade started";
            m_fade.start();
        });
    }

    /**
     * @brief Cancel the hold or fade immediately. No input arguments.
     * @post No badge remains, including after repeated cancellation.
     */
    void hide()
    {
        m_fade.stop();
        m_item.reset();
    }

private:
    std::unique_ptr<KWin::ImageItem> m_item; ///< Visual child owned only for this cue.
    QVariantAnimation m_fade; ///< Idle during the hold, active only for the fade.
};
}
