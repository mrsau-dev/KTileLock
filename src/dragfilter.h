// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Move confined fullscreen windows and resize the active one using KWin input.
 */
#pragma once

#include "geometry.h"
#include "draggeometry.h"

#include <cursorsource.h>
#include <effect/effecthandler.h>
#include <input_event.h>
#include <options.h>
#include <outline.h>
#include <pointer_input.h>
#include <tiles/customtile.h>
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
        connect(&m_preview, &QTimer::timeout, this, [this] { updateDrag(false); });
        // Shift can change while the pointer is stationary.
        connect(KWin::input(), &KWin::InputRedirection::keyboardModifiersChanged,
                this, &DragFilter::updateTile);
        connect(KWin::workspace(), &KWin::Workspace::windowActivated, this, &DragFilter::reset);
        // A layout change invalidates anchors. A window crossing a seam does not.
        connect(KWin::workspace(), &KWin::Workspace::outputsChanged, this, &DragFilter::reset);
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
     * @brief Identify the frame being positioned by this filter.
     * @param[in] window Live window reporting a geometry change.
     * @return True through the final release or Escape update, including
     *         synchronous changes to KWin's preferred output.
     */
    bool dragging(const KWin::Window *window) const
    {
        return m_target == window && m_button != Qt::NoButton;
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
        clearTile();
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
        if (m_button != Qt::NoButton && event->buttons.testFlag(m_button)) {
            if (m_target) {
                m_position = event->position;
                if (!m_preview.isActive()) {
                    m_preview.start();
                }
            }
            return true;
        }
        // If another filter handled release, cancel the queued preview before
        // a new hover can replace the old target and inherit its drag anchor.
        if (m_button != Qt::NoButton) {
            m_button = Qt::NoButton;
            reset();
        }
        if (event->buttons == Qt::NoButton && !event->modifiersRelevantForShortcuts) {
            selectTarget(event->position, DragMode::Resize);
        } else if (m_target) {
            reset();
        }
        return false;
    }

    /**
     * @brief Match the exact button that started a move or resize.
     * @param[in] event Button state after KWin has updated pointer focus.
     * @return True for the captured pair. Other presses and ordinary clicks
     *         remain available to the application and KDE shortcuts.
     */
    bool pointerButton(KWin::PointerButtonEvent *event) override
    {
        if (event->state == KWin::PointerButtonState::Released) {
            if (m_button == Qt::NoButton || event->button != m_button) {
                return false;
            }
            m_position = event->position;
            updateDrag(true);
            if (m_target && m_last != m_start) {
                m_target->setFullscreenGeometryRestore(m_last);
            }
            m_button = Qt::NoButton;
            reset();
            return true;
        }
        // Do not let an additional button cancel the active grab.
        if (event->buttons != event->button) {
            return false;
        }
        m_button = Qt::NoButton;
        reset();
        const auto modifiers = event->modifiersRelevantForShortcuts;
        const bool resize = event->button == Qt::LeftButton && !modifiers;
        if (!resize && !isMoveGesture(event->button, modifiers)) {
            return false;
        }
        selectTarget(event->position, resize ? DragMode::Resize : DragMode::Move);
        if (!m_target) {
            return false;
        }
        m_button = event->button;
        m_origin = m_position = event->position;
        m_last = m_start = m_target->frameGeometry();
        if (resize) {
            // Include the existing overhang so a window dropped on a smaller
            // display can shrink from any visible grip without first jumping.
            const QRectF screen = KWin::workspace()->clientArea(KWin::FullScreenArea, m_target, m_origin);
            m_area = screen.united(m_start);
        }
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
            m_escape = m_button != Qt::NoButton && m_target;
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
        if (m_button == Qt::NoButton || !m_mouse || m_mouse->source() == &m_shape || !validDrag()
            || KWin::input()->isSelectingWindow() || !KWin::effects || KWin::effects->isScreenLocked()
            || KWin::effects->isMouseInterception() || KWin::effects->activeFullScreenEffect()) {
            return;
        }
        m_previous = m_mouse->source();
        m_mouse->setSource(&m_shape);
    }

    /**
     * @brief Allow Meta + right-drag alongside KDE's left-button move binding.
     * @param[in] button Single button that started this gesture.
     * @param[in] modifiers Effective shortcut modifiers at button press.
     * @return True for an enabled move gesture. Ordinary right-clicks,
     *         extra modifiers and inhibited shortcuts stay with KDE or the app.
     */
    static bool isMoveGesture(Qt::MouseButton button, Qt::KeyboardModifiers modifiers)
    {
        if (KWin::workspace()->globalShortcutsDisabled()) {
            return false;
        }
        if (button == Qt::RightButton) {
            return modifiers == Qt::MetaModifier;
        }
        if (button != Qt::LeftButton || !KWin::options
            || modifiers != KWin::options->commandAllModifier()) {
            return false;
        }
        const auto action = KWin::options->commandAll1();
        return action == KWin::Options::MouseMove || action == KWin::Options::MouseUnrestrictedMove;
    }

    /**
     * @brief Apply the same eligibility rules at press, preview and release.
     * @param[in] window Pointer target at press or the captured window thereafter.
     * @param[in] mode Explicit modifier move or unmodified edge resize.
     * @return True if the locked window can accept this operation. Only a move
     *         can start without keyboard focus, so ordinary clicks on inactive
     *         windows still reach KDE and the client.
     */
    bool acceptsDrag(KWin::Window *window, DragMode mode) const
    {
        return window && (mode == DragMode::Move || window->isActive())
            && m_eligible(window, mode) && !KWin::input()->pointer()->isConstrained();
    }

    /**
     * @brief Validate a delayed preview, allowing the frame to change outputs.
     * @return True while the captured window still accepts this gesture.
     */
    bool validDrag() const
    {
        return acceptsDrag(m_target, m_mode);
    }

    /**
     * @brief End a tile preview on key release, drop or cancellation.
     * @post Hides only the outline we set. KWin shares it with other actions.
     */
    void clearTile()
    {
        if (m_outline && m_outline->geometry() == m_tile.rounded()) {
            m_outline->hide();
        }
        m_outline.clear();
        m_tile = {};
    }

    /**
     * @brief Resolve the current desktop's tile under the global pointer.
     * @pre Called on modifier changes and drag updates, including release.
     * @post Shows KWin's outline for Shift moves only. Retains geometry,
     *       never a tile pointer that a layout edit could invalidate.
     */
    void updateTile()
    {
        if (m_button == Qt::NoButton || m_mode != DragMode::Move || !m_target) {
            return;
        }
        if (!KWin::input()->keyboardModifiers().testFlag(Qt::ShiftModifier)) {
            clearTile();
            return;
        }
        auto *ws = KWin::workspace();
        auto *output = ws->outputAt(m_position);
        const auto *root = output ? ws->rootTile(output) : nullptr;
        const KWin::Tile *tile = root && root->childCount() ? root->pick(m_position) : root;
        const auto frame = tile && !tile->childCount() ? tile->windowGeometry() : KWin::RectF{};
        auto *outline = ws->outline();
        if (!frame.isValid() || !outline
            || (outline->isActive() && (!m_outline || outline->geometry() != m_tile.rounded()))) {
            clearTile();
            return;
        }
        if (frame != m_tile || !outline->isActive()) {
            m_tile = frame;
            m_outline = outline;
            outline->show(frame.rounded());
        }
    }

    /**
     * @brief Request the latest position or size using the fixed press anchor.
     * @param[in] dropping True for the final button release. A Shift preview
     *            changes the size only on drop, never while crossing tiles.
     * @post Updates only the fullscreen geometry. A lost target cancels the
     *       interaction. Restore geometry changes only on successful release.
     */
    void updateDrag(bool dropping)
    {
        if (!validDrag()) {
            reset();
            return;
        }
        updateTile();
        const QPointF offset = m_position - m_origin;
        QRectF next;
        if (m_mode == DragMode::Resize) {
            next = dragFrame(m_start, m_area, m_edges, offset, m_target->minSize(), m_target->maxSize());
        } else {
            next = dropping && m_tile.isValid() ? QRectF(m_tile) : movedFrame(m_start, offset);
        }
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
     * @brief Select the exposed fullscreen frame and show a themed drag cursor.
     * @param[in] point Global pointer position at hover or press.
     * @param[in] mode Moving may start anywhere. Resizing requires a grip.
     * @post A covered, constrained, untracked or unlocked window keeps
     *       normal pointer handling. Never take ownership of KWin's cursor.
     */
    void selectTarget(QPointF point, DragMode mode)
    {
        auto *pointer = KWin::input()->pointer();
        auto *window = pointer->focus();
        if (!acceptsDrag(window, mode)) {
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
        // The pointer can be on the other half of a window straddling a seam.
        if (KWin::input()->findToplevel(point) != window) {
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
    Qt::MouseButton m_button = Qt::NoButton; ///< Consume only this button's release.
    bool m_escape = false; ///< Consume the release after a cancellation.
    QPointF m_origin; ///< Pointer press, in logical screen coordinates.
    QPointF m_position; ///< Latest pointer sample.
    QRectF m_area; ///< Resize bounds including any existing overhang at press time.
    QRectF m_start; ///< Original frame for anchoring and cancellation.
    QRectF m_last; ///< Last requested frame, independent of client latency.
    QPointer<KWin::Outline> m_outline; ///< Shared KWin outline while previewing a tile.
    KWin::RectF m_tile; ///< Proposed drop frame, empty during free movement.
};
}
