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
            qCDebug(indicatorLog) << "Lock faded";
        });
    }

    /**
     * @brief Paint a translucent lock at three times its logical resolution.
     * @return Premultiplied image with a transparent exterior and a dark rounded inset.
     */
    static QImage artwork()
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
        shackle.moveTo(35, 41);
        shackle.lineTo(35, 35);
        shackle.arcTo(35, 22, 26, 26, 180, -180);
        shackle.lineTo(61, 41);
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
     * @brief Confirm a lock once the client has committed its confined size.
     * @param[in] frame KWin's visual window container, or null during teardown.
     * @post A renderer-specific child follows the frame for 800 ms, then fades.
     *       A missing scene leaves the window and compositor unchanged.
     */
    void show(KWin::Item *frame)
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
        m_item->setImage(artwork());
        // Keep the badge centered on live resize without restarting its timer.
        const auto center = [this, frame] {
            const auto rect = bounds(frame->size());
            m_item->setSize(rect.size());
            m_item->setPosition(rect.topLeft());
        };
        center();
        QObject::connect(frame, &KWin::Item::sizeChanged, m_item.get(), center);
        // Destroying the image on unlock or close cancels this callback.
        qCDebug(indicatorLog) << "Lock shown";
        QTimer::singleShot(800, Qt::PreciseTimer, m_item.get(), [this] {
            qCDebug(indicatorLog) << "Fade started";
            m_fade.start();
        });
    }

    /**
     * @brief Cancel the hold or fade immediately. No input arguments.
     * @post No badge remains, including after repeated unlock requests.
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
