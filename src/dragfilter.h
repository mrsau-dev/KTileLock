// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Move and resize the active confined fullscreen window using KWin input.
 */
#pragma once

#include "geometry.h"
#include "draggeometry.h"

#include <cursorsource.h>
#include <effect/effecthandler.h>
#include <input_event.h>
#include <options.h>
#include <pointer_input.h>
#include <wayland_server.h>
#include <window.h>
#include <workspace.h>
#include <QPointer>
#include <QTimer>
#include <functional>
#include <utility>

namespace TileFullscreen
{
/// The drag type stays fixed even if the modifier is lifted.
enum class DragMode { Move, Resize };

/// One pointer grab per compositor. No input surface is placed over the video.
class DragFilter final : public QObject, public KWin::InputEventFilter
{
public:
    /**
     * @brief Install a filter after screen locking, effects and native resizing.
     * @param[in] eligible Policy lookup for a live window and requested operation.
     * @post Observes input until destruction. Motion is combined into at most
     *       one preview per 16 ms, with an immediate final update on release.
     */
    explicit DragFilter(std::function<bool(KWin::Window *, DragMode)> eligible)
        : InputEventFilter(KWin::InputFilterOrder::Decoration)
        , m_eligible(std::move(eligible))
    {
        m_preview.setInterval(16);
        m_preview.setSingleShot(true);
        connect(&m_preview, &QTimer::timeout, this, &DragFilter::preview);
        connect(KWin::workspace(), &KWin::Workspace::windowActivated, this, &DragFilter::reset);
        if (auto *server = KWin::waylandServer()) {
            connect(server, &KWin::WaylandServer::lockStateChanged, this, &DragFilter::reset);
        }
        KWin::input()->installInputEventFilter(this);
    }

    /**
     * @brief Release the temporary cursor before destroying its source.
     * @post KWin automatically unregisters the input filter in the base destructor.
     */
    ~DragFilter() override
    {
        reset();
    }

    /**
     * @brief Stop tracking a disappearing or changing window.
     * @param[in] window Window about to leave the current interaction.
     * @post Clears only this window's drag and cursor, preserving other windows.
     */
    void forget(KWin::Window *window)
    {
        if (window == m_target) {
            reset();
        }
    }

    /**
     * @brief Drop a preview and restore the cursor if it still belongs to us.
     * @post No pending timer can touch a stale window. The matching release
     *       of a consumed press remains reserved until the button is lifted.
     */
    void reset()
    {
        if (m_cursorChange) {
            disconnect(m_cursorChange);
            m_cursorChange = {};
        }
        m_preview.stop();
        m_target.clear();
        m_edges = {};
        if (m_mouse && m_mouse->source() == &m_shape) {
            m_mouse->setSource(m_previous);
        }
        m_mouse.clear();
        m_previous.clear();
    }

    /**
     * @brief Track an edge cursor or update the latest pointer displacement.
     * @param[in] event Motion in global output coordinates, valid during dispatch.
     * @return True only during an owned drag. Hover motion reaches the client.
     */
    bool pointerMotion(KWin::PointerMotionEvent *event) override
    {
        if (m_pressed && event->buttons.testFlag(Qt::LeftButton)) {
            if (m_target) {
                m_position = event->position;
                if (!m_preview.isActive()) {
                    m_preview.start();
                }
            }
            return true;
        }
        m_pressed = false;
        if (event->buttons == Qt::NoButton && !event->modifiersRelevantForShortcuts) {
            selectTarget(event->position, DragMode::Resize);
        } else if (m_target) {
            reset();
        }
        return false;
    }

    /**
     * @brief Claim a KDE move gesture or a plain left press on a resize grip.
     * @param[in] event Button state after KWin has updated pointer focus.
     * @return True for the captured pair. Other presses and ordinary clicks
     *         remain available to the application and KDE shortcuts.
     */
    bool pointerButton(KWin::PointerButtonEvent *event) override
    {
        if (event->button != Qt::LeftButton) {
            return false;
        }
        if (event->state == KWin::PointerButtonState::Released) {
            if (!m_pressed) {
                return false;
            }
            m_pressed = false;
            m_position = event->position;
            preview();
            if (m_target && m_last != m_start) {
                m_target->setFullscreenGeometryRestore(m_last);
            }
            reset();
            return true;
        }
        m_pressed = false;
        reset();
        const auto modifiers = event->modifiersRelevantForShortcuts;
        if (event->buttons != Qt::LeftButton || (modifiers && !isMoveGesture(modifiers))) {
            return false;
        }
        selectTarget(event->position, modifiers ? DragMode::Move : DragMode::Resize);
        if (!m_target) {
            return false;
        }
        m_pressed = true;
        m_origin = m_position = event->position;
        m_last = m_start = m_target->frameGeometry();
        m_area = output(m_target);
        // The client may answer the last hover with its own cursor after the press.
        m_cursorChange = connect(m_mouse, &KWin::Cursor::cursorChanged, this,
                                 &DragFilter::keepDragCursor, Qt::QueuedConnection);
        return true;
    }

    /**
     * @brief Cancel a drag with Escape without closing the fullscreen client.
     * @param[in] event Keyboard event owned by KWin.
     * @return True only for the Escape sequence that cancels an active drag.
     */
    bool keyboardKey(KWin::KeyboardKeyEvent *event) override
    {
        if (event->key != Qt::Key_Escape) {
            return false;
        }
        if (event->state == KWin::KeyboardKeyState::Pressed) {
            m_escape = m_pressed && m_target;
            if (m_escape) {
                if (m_last != m_start && validDrag()) {
                    m_target->moveResize(m_start);
                }
                reset();
            }
        } else if (event->state == KWin::KeyboardKeyState::Released) {
            return std::exchange(m_escape, false);
        }
        return m_escape;
    }

private:
    /**
     * @brief Keep the grab visible when a late client cursor update arrives.
     * @post Remember the newest client cursor for release. Yield to desktop
     *       effects, selection and the lock screen, and ignore stale callbacks.
     */
    void keepDragCursor()
    {
        if (!m_pressed || !m_mouse || m_mouse->source() == &m_shape || !validDrag()
            || KWin::input()->isSelectingWindow() || !KWin::effects || KWin::effects->isScreenLocked()
            || KWin::effects->isMouseInterception() || KWin::effects->activeFullScreenEffect()) {
            return;
        }
        m_previous = m_mouse->source();
        m_mouse->setSource(&m_shape);
    }

    /**
     * @brief Respect the desktop's configured modifier and left-button action.
     * @param[in] modifiers Effective shortcut modifiers at button press.
     * @return True for KDE's move binding only. Respect shortcut inhibition
     *         and leave a remapped left button or extra modifiers to KWin.
     */
    static bool isMoveGesture(Qt::KeyboardModifiers modifiers)
    {
        if (!KWin::options || KWin::workspace()->globalShortcutsDisabled()
            || modifiers != KWin::options->commandAllModifier()) {
            return false;
        }
        const auto action = KWin::options->commandAll1();
        return action == KWin::Options::MouseMove || action == KWin::Options::MouseUnrestrictedMove;
    }

    /**
     * @brief Obtain the bounds used for fullscreen requests.
     * @param[in] window Live window under the pointer.
     * @return Global output bounds, or an empty rectangle during disconnection.
     */
    static QRectF output(KWin::Window *window)
    {
        return window->output() ? QRectF(KWin::workspace()->clientArea(
            KWin::FullScreenArea, window, window->output())) : QRectF();
    }

    /**
     * @brief Verify a delayed preview still belongs to the same fullscreen frame.
     * @return True when the window, mode, focus and output still permit a drag.
     */
    bool validDrag() const
    {
        return m_target && m_target->isActive() && m_eligible(m_target, m_mode)
            && output(m_target) == m_area && !KWin::input()->pointer()->isConstrained();
    }

    /**
     * @brief Request the latest position or size using the fixed press anchor.
     * @post Updates only the fullscreen geometry. A lost target cancels the
     *       interaction. Restore geometry changes only on successful release.
     */
    void preview()
    {
        if (!validDrag()) {
            reset();
            return;
        }
        const QPointF offset = m_position - m_origin;
        const QRectF next = m_mode == DragMode::Move
            ? movedFrame(m_start, m_area, offset)
            : dragFrame(m_start, m_area, m_edges, offset, m_target->minSize(), m_target->maxSize());
        if (next != m_last) {
            m_last = next;
            m_target->moveResize(next);
        }
    }

    /**
     * @brief Choose the directional cursor for an edge or a corner.
     * @param[in] edges Nonempty hit-test result.
     * @return A Qt resize shape matching the direction of the drag.
     */
    static Qt::CursorShape cursorShape(Qt::Edges edges)
    {
        if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge)) {
            return Qt::SizeFDiagCursor;
        }
        if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge)) {
            return Qt::SizeBDiagCursor;
        }
        return edges & (Qt::LeftEdge | Qt::RightEdge) ? Qt::SizeHorCursor : Qt::SizeVerCursor;
    }

    /**
     * @brief Select the active fullscreen frame and show a themed drag cursor.
     * @param[in] point Global pointer position at hover or press.
     * @param[in] mode Moving may start anywhere. Resizing requires a grip.
     * @post A covered, constrained, untracked or monitor-sized window keeps
     *       normal pointer handling. Never take ownership of KWin's cursor.
     */
    void selectTarget(QPointF point, DragMode mode)
    {
        auto *pointer = KWin::input()->pointer();
        auto *window = pointer->focus();
        if (!window || !window->isActive() || !window->isFullScreen()
            || !m_eligible(window, mode) || pointer->isConstrained()) {
            if (m_mouse) {
                reset();
            }
            return;
        }
        const QRectF frame = window->frameGeometry();
        const auto edges = mode == DragMode::Resize ? resizeEdges(frame, point) : Qt::Edges{};
        if (!frame.contains(point) || (mode == DragMode::Resize && !edges)) {
            reset();
            return;
        }
        const auto area = output(window);
        if (!usable(frame, area) || !area.contains(frame) || KWin::input()->findToplevel(point) != window) {
            reset();
            return;
        }
        auto *mouse = KWin::Cursors::self()->mouse();
        if (window == m_target && m_mode == mode && m_edges == edges && mouse->source() == &m_shape) {
            return;
        }
        reset();
        m_target = window;
        m_mode = mode;
        m_edges = edges;
        m_shape.setTheme(pointer->cursorTheme());
        m_shape.setShape(mode == DragMode::Move ? Qt::ClosedHandCursor : cursorShape(edges));
        m_mouse = mouse;
        m_previous = mouse->source();
        mouse->setSource(&m_shape);
    }

    std::function<bool(KWin::Window *, DragMode)> m_eligible; ///< Current confinement policy.
    QPointer<KWin::Window> m_target; ///< Hovered window or owner of the current drag.
    QPointer<KWin::Cursor> m_mouse; ///< Compositor cursor, weak during shutdown.
    QMetaObject::Connection m_cursorChange; ///< Watch cursor updates only during a grab.
    QPointer<KWin::CursorSource> m_previous; ///< Original client or compositor cursor.
    KWin::ShapeCursorSource m_shape; ///< Move or resize cursor using the desktop theme.
    DragMode m_mode = DragMode::Resize; ///< Operation selected at press time.
    Qt::Edges m_edges; ///< Fixed grip during a drag.
    QTimer m_preview; ///< Coalesce motion from fast pointing devices.
    bool m_pressed = false; ///< Match a consumed left press to its release.
    bool m_escape = false; ///< Consume the release after a cancellation.
    QPointF m_origin; ///< Pointer press, in logical screen coordinates.
    QPointF m_position; ///< Latest pointer sample.
    QRectF m_area; ///< Output bounds at press time.
    QRectF m_start; ///< Original frame for anchoring and cancellation.
    QRectF m_last; ///< Last requested frame, independent of client latency.
};
}
