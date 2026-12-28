// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Drive pointer events only in a dedicated virtual KWin test process.
 */
#include <plugin.h>
#include <input.h>
#include <pointer_input.h>
#include <keyboard_input.h>
#include <outline.h>
#include <tiles/customtile.h>
#include <cursorsource.h>
#include <window.h>
#include <workspace.h>
#include <wayland_server.h>
#include <wayland/seat.h>
#include <QCoreApplication>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <linux/input-event-codes.h>

namespace
{
using namespace KWin;

/// Virtual input source, compiled only into the independent test fixture.
class ResizeProbe final : public Plugin
{
public:
    /**
     * @brief Wait for the private test window to map.
     * @post A timer advances the deterministic drag sequence. Never connects
     *       to another process or sends input to the host compositor.
     */
    ResizeProbe()
    {
        // The headless backend has no physical mouse to announce to clients.
        waylandServer()->seat()->setHasPointer(true);
        connect(&m_timer, &QTimer::timeout, this, &ResizeProbe::advance);
        m_timer.start(450);
    }

private:
    /**
     * @brief Obtain a monotonic timestamp for a test event.
     * @return Microseconds since the steady clock epoch.
     */
    static std::chrono::microseconds now()
    {
        using namespace std::chrono;
        return duration_cast<microseconds>(steady_clock::now().time_since_epoch());
    }

    /**
     * @brief Place the virtual pointer at a global coordinate.
     * @param[in] point Global position across the virtual outputs.
     * @post Completes one motion frame via KWin's normal input filters.
     */
    static void move(QPointF point)
    {
        input()->pointer()->processMotionAbsolute(point, now());
        input()->pointer()->processFrame();
    }

    /**
     * @brief Press or release one virtual mouse button.
     * @param[in] state Button state to dispatch.
     * @param[in] code Linux mouse button code, left by default.
     * @post KWin processes a complete button frame.
     */
    static void button(PointerButtonState state, quint32 code = BTN_LEFT)
    {
        input()->pointer()->processButton(code, state, now());
        input()->pointer()->processFrame();
    }

    /**
     * @brief Send one key to the virtual window.
     * @param[in] code Linux key code for Escape or F11.
     * @post Delivers a matched press and release.
     */
    static void key(quint32 code)
    {
        input()->keyboard()->processKey(code, KeyboardKeyState::Pressed, now());
        input()->keyboard()->processKey(code, KeyboardKeyState::Released, now());
    }

    /**
     * @brief Hold or release the configured move modifier in the test seat.
     * @param[in] held True for press, false for release.
     * @post The next virtual mouse event carries the updated modifiers.
     */
    static void modifier(bool held)
    {
        const auto code = qEnvironmentVariable("KTILELOCK_TEST_MODIFIER") == "Alt" ? KEY_LEFTALT : KEY_LEFTMETA;
        input()->keyboard()->processKey(code, held ? KeyboardKeyState::Pressed : KeyboardKeyState::Released, now());
    }

    /**
     * @brief Verify each committed frame before sending the next input.
     * @post Stops with a diagnostic on a mismatch. Success requires live
     *       resize, movement, cancellation, release, and windowed restoration.
     */
    void advance()
    {
        if (m_inactiveTarget) {
            dragInactiveWindow();
            return;
        }
        auto *window = workspace()->activeWindow();
        if (!window || !window->isNormalWindow()) {
            return;
        }
        const QRectF frame = window->frameGeometry();
        const bool full = window->isFullScreen();
        const auto right = frame.center().y();
        const auto pressed = PointerButtonState::Pressed;
        const auto released = PointerButtonState::Released;
        qInfo() << "Resize test" << m_step << frame << full;
        if (m_video && !window->caption().contains("KTileLock video")) {
            return;
        }
        if (m_cross && m_step >= 11) {
            crossOutputs(window, frame);
            return;
        }
        switch (m_step) {
        case 0:
            if (full || frame.width() > 1400 || frame.width() < 300) {
                return;
            }
            window->moveResize({m_cross ? 1420.0 : 140.0, 100, 800, 500});
            break;
        case 1:
            m_original = frame;
            enter(frame);
            break;
        case 2:
            if (!full || frame != m_original || (m_video && !window->caption().contains("video playing"))) {
                return;
            }
            if (m_cross && m_inactiveStep == 0) {
                // Give another client focus before the first click or resize.
                m_inactiveTarget = window;
                auto env = QProcessEnvironment::systemEnvironment();
                env.insert("CHECK_RESIZE", "1");
                env.insert("QT_QPA_PLATFORM", "wayland");
                m_other.setProcessEnvironment(env);
                m_other.start("./build/wayland-test", QStringList{});
                return;
            }
            // The Qt client counts ordinary clicks. A video would pause on this click.
            if (!m_video) {
                move(frame.center());
                button(pressed);
                button(released);
                // In browsers a plain right-click opens a menu and takes focus.
                if (m_cross && qEnvironmentVariable("client") == "qt") {
                    button(pressed, BTN_RIGHT);
                    button(released, BTN_RIGHT);
                }
            }
            move({frame.right() - 2, right});
            break;
        case 3: {
            if (qEnvironmentVariable("KTILELOCK_RESIZE_DISABLED") == "1") {
                // With the feature off, even a grip press belongs to the client.
                button(pressed);
                move({frame.right() - 80, right});
                button(released);
                break;
            }
            auto *cursor = qobject_cast<ShapeCursorSource *>(Cursors::self()->mouse()->source());
            if (!cursor || cursor->shape() != CursorShape(Qt::SizeHorCursor).name()) {
                qWarning() << "Resize cursor missing" << (cursor ? cursor->shape() : QByteArray());
                return;
            }
            button(pressed);
            // A burst must resize from the original press, without adding
            // each sample to a stale frame or dropping the last position.
            for (int dx = 1; dx <= 80; ++dx) {
                move({frame.right() - 2 + dx, right});
            }
            break;
        }
        case 4:
            if (qEnvironmentVariable("KTILELOCK_RESIZE_DISABLED") == "1") {
                if (full && frame == m_original) {
                    m_expected = frame;
                    m_step = 7; // Moving must work independently of the resize setting.
                }
                return;
            }
            if (!full || frame != m_original.adjusted(0, 0, 80, 0)) {
                return;
            }
            key(KEY_ESC);
            button(released);
            break;
        case 5:
            if (!full || frame != m_original) {
                return;
            }
            move(frame.topLeft() + QPointF(2, 2));
            button(pressed);
            move(frame.topLeft() - QPointF(48, 28));
            break;
        case 6:
            if (!full || frame != m_original.adjusted(-50, -30, 0, 0)) {
                return;
            }
            m_expected = m_original.adjusted(-70, -45, 0, 0);
            move(m_expected.topLeft() + QPointF(2, 2));
            button(released);
            break;
        case 7:
            if (!full || frame != m_expected || QRectF(window->fullscreenGeometryRestore()) != frame
                || (m_video && !window->caption().contains("video playing"))) {
                return;
            }
            move(frame.center());
            modifier(true);
            button(pressed);
            move(frame.center() + QPointF(145, 70));
            break;
        case 8: {
            if (qEnvironmentVariable("KTILELOCK_MOVE_DISABLED") == "1") {
                button(released);
                modifier(false);
                if (full && frame == m_expected) {
                    m_timer.stop();
                    qInfo("PASS: disabled movement leaves the resized frame unchanged");
                }
                return;
            }
            auto *cursor = qobject_cast<ShapeCursorSource *>(Cursors::self()->mouse()->source());
            if (!full || frame != m_expected.translated(145, 70) || !cursor
                || cursor->shape() != CursorShape(Qt::ClosedHandCursor).name()) {
                qWarning() << "Resize test move mismatch" << frame << (cursor ? cursor->shape() : QByteArray());
                return;
            }
            modifier(false);
            key(KEY_ESC);
            button(released);
            break;
        }
        case 9:
            if (!full || frame != m_expected || QRectF(window->fullscreenGeometryRestore()) != frame) {
                return;
            }
            // Even at a corner the modifier means move. Releasing it before
            // the button must not switch a live drag to a resize.
            move(frame.topLeft() + QPointF(2, 2));
            modifier(true);
            button(pressed);
            modifier(false);
            move(frame.topLeft() + QPointF(260, 100));
            break;
        case 10:
            if (!full || frame != m_expected.translated(258, 98)) {
                return;
            }
            m_expected.translate(310, 120);
            move(m_expected.topLeft() + QPointF(2, 2));
            button(released);
            break;
        case 11:
            if (!full || frame != m_expected || QRectF(window->fullscreenGeometryRestore()) != frame
                || (m_video && !window->caption().contains("video playing"))) {
                return;
            }
            key(m_video ? KEY_ESC : KEY_F11);
            break;
        case 12:
            if (full || frame != m_expected) {
                return;
            }
            enter(frame);
            break;
        case 13:
            if (!full || frame != m_expected || (m_video && !window->caption().contains("video playing"))) {
                return;
            }
            m_timer.stop();
            qInfo("PASS: fullscreen drag, cursor, Escape, placement, exit and re-entry");
            break;
        }
        ++m_step;
    }

    /**
     * @brief Drag the original locked client while the second client has focus.
     * @pre Called on timer ticks after starting the second Wayland client.
     * @post Verifies both move buttons, the first preview and the saved drop.
     *       Restores the initial frame and focus for the resize tests.
     */
    void dragInactiveWindow()
    {
        auto *other = workspace()->activeWindow();
        if (!other || !other->isNormalWindow() || other == m_inactiveTarget) {
            return;
        }
        const QRectF frame = m_inactiveTarget->frameGeometry();
        const auto offset = QPointF(-120, -15);
        switch (m_inactiveStep) {
        case 0:
            // Keep the press point exposed even when both clients opened on
            // the same monitor. Moving the helper leaves it active.
            other->move(QPointF(100, 100));
            break;
        case 1:
        case 3: {
            const bool first = m_inactiveStep == 1;
            const QRectF start = first ? m_original : m_original.translated(offset);
            if (frame != start || !m_inactiveTarget->isFullScreen()) {
                return;
            }
            move(start.center());
            if (input()->pointer()->focus() != m_inactiveTarget || m_inactiveTarget->isActive()) {
                return;
            }
            modifier(true);
            button(PointerButtonState::Pressed, first ? BTN_LEFT : BTN_RIGHT);
            move(start.center() + (first ? offset : -offset));
            break;
        }
        case 2:
        case 4: {
            const bool first = m_inactiveStep == 2;
            const QRectF expected = first ? m_original.translated(offset) : m_original;
            if (m_inactiveTarget->isInteractiveMove() || m_inactiveTarget->isInteractiveResize() || frame != expected) {
                qFatal("Resize test: inactive drag went to (%g,%g), expected (%g,%g)",
                       frame.x(), frame.y(), expected.x(), expected.y());
            }
            button(PointerButtonState::Released, first ? BTN_LEFT : BTN_RIGHT);
            modifier(false);
            if (m_inactiveTarget->fullscreenGeometryRestore() != expected) {
                qFatal("Resize test: inactive drag lost its drop position");
            }
            if (!first) {
                workspace()->activateWindow(m_inactiveTarget);
                m_inactiveTarget.clear();
                m_other.terminate();
                qInfo("PASS: first locked drag with another window active, both buttons");
            }
            break;
        }
        }
        ++m_inactiveStep;
    }

    /**
     * @brief Move from the middle monitor to the left, cancel, then cross
     *        both seams, regrab a straddling frame and drop on the right.
     * @param[in] window Active client of the isolated virtual compositor.
     * @param[in] frame Committed frame on this tick.
     * @post Reports success only after exit and re-entry at the new position.
     */
    void crossOutputs(Window *window, const QRectF &frame)
    {
        const bool full = window->isFullScreen();
        const auto pressed = PointerButtonState::Pressed;
        const auto released = PointerButtonState::Released;
        const QRectF left(100, 120, m_expected.width(), m_expected.height());
        const QRectF seam(930, 90, m_expected.width(), m_expected.height());
        const QRectF right(2700, 145, m_expected.width(), m_expected.height());
        if (m_step != 16 && m_step != 21 && m_step != 30
            && (!full || (m_video && !window->caption().contains("video playing")))) {
            return;
        }
        if (m_step >= 22) {
            checkSnap(window, frame, right);
            return;
        }
        switch (m_step) {
        case 11:
            if (frame != m_expected || workspace()->outputs().size() != 3) {
                return;
            }
            move(frame.center());
            modifier(true);
            button(pressed, BTN_RIGHT);
            move(left.center());
            break;
        case 12:
            if (frame != left || window->output() != workspace()->outputAt(left.center())) {
                return;
            }
            modifier(false);
            key(KEY_ESC);
            button(released, BTN_RIGHT);
            break;
        case 13:
            if (frame != m_expected || QRectF(window->fullscreenGeometryRestore()) != m_expected) {
                return;
            }
            move(frame.center());
            modifier(true);
            button(pressed, BTN_LEFT);
            move(left.center());
            break;
        case 14:
            if (frame != left) {
                return;
            }
            move(seam.center());
            button(released, BTN_LEFT);
            modifier(false);
            break;
        case 15:
            if (frame != seam || QRectF(window->fullscreenGeometryRestore()) != seam) {
                return;
            }
            key(m_video ? KEY_ESC : KEY_F11);
            break;
        case 16:
            if (full || frame != seam) {
                return;
            }
            enter(frame);
            break;
        case 17:
            if (frame != seam) {
                return;
            }
            // The grip is on the left output, the window center on the middle one.
            move({frame.left() + 2, frame.center().y()});
            button(pressed);
            move({frame.left() + 52, frame.center().y()});
            break;
        case 18:
            if (frame != seam.adjusted(50, 0, 0, 0)) {
                return;
            }
            key(KEY_ESC);
            button(released);
            break;
        case 19:
            if (frame != seam) {
                return;
            }
            move(frame.center());
            modifier(true);
            button(pressed, BTN_RIGHT);
            modifier(false);
            move(right.center());
            break;
        case 20:
            if (frame != right || window->output() != workspace()->outputAt(right.center())) {
                return;
            }
            button(released, BTN_RIGHT);
            key(m_video ? KEY_ESC : KEY_F11);
            break;
        case 21:
            if (full || frame != right) {
                return;
            }
            enter(frame);
            break;
        }
        ++m_step;
    }

    /**
     * @brief Exercise the Shift handoff, native outline and final tile size.
     * @param[in] window Focused client on the private three-monitor desktop.
     * @param[in] frame Current committed geometry.
     * @param[in] start Expected frame before the first Shift gesture.
     * @post Checks cancellation, both buttons, free movement after releasing
     *       Shift, a cross-monitor snap and restoration through fullscreen.
     */
    void checkSnap(Window *window, const QRectF &frame, const QRectF &start)
    {
        const QPointF destination(1920, 400);
        auto *root = workspace()->rootTile(workspace()->outputAt(destination));
        if (!root) {
            return;
        }
        if (!root->childCount()) {
            root->split(Tile::LayoutDirection::Horizontal);
        }
        const auto *tile = root->pick(destination);
        if (!tile || tile == root) {
            return;
        }
        const auto target = tile->windowGeometry();
        const auto *outline = workspace()->outline();
        const bool highlighted = outline->isActive() && outline->geometry() == target.rounded();
        const auto pressed = PointerButtonState::Pressed;
        const auto released = PointerButtonState::Released;
        switch (m_step) {
        case 22:
            if (frame != start) {
                return;
            }
            move(frame.center());
            modifier(true);
            button(pressed);
            modifier(false);
            move(destination);
            input()->keyboard()->processKey(KEY_LEFTSHIFT, KeyboardKeyState::Pressed, now());
            break;
        case 23:
            if (!highlighted || frame.size() != start.size()) {
                return;
            }
            input()->keyboard()->processKey(KEY_LEFTSHIFT, KeyboardKeyState::Released, now());
            break;
        case 24:
            if (outline->isActive() || frame.size() != start.size()) {
                return;
            }
            input()->keyboard()->processKey(KEY_LEFTSHIFT, KeyboardKeyState::Pressed, now());
            break;
        case 25:
            if (!highlighted) {
                return;
            }
            key(KEY_ESC);
            button(released);
            input()->keyboard()->processKey(KEY_LEFTSHIFT, KeyboardKeyState::Released, now());
            break;
        case 26:
            if (outline->isActive() || frame != start) {
                return;
            }
            move(frame.center());
            modifier(true);
            button(pressed, BTN_RIGHT);
            modifier(false);
            input()->keyboard()->processKey(KEY_LEFTSHIFT, KeyboardKeyState::Pressed, now());
            break;
        case 27:
            if (!outline->isActive() || highlighted) {
                return;
            }
            move(destination);
            break;
        case 28:
            if (!highlighted || frame.size() != start.size()) {
                return;
            }
            button(released, BTN_RIGHT);
            input()->keyboard()->processKey(KEY_LEFTSHIFT, KeyboardKeyState::Released, now());
            break;
        case 29:
            if (outline->isActive() || frame != target || window->fullscreenGeometryRestore() != target) {
                return;
            }
            key(m_video ? KEY_ESC : KEY_F11);
            break;
        case 30:
            if (window->isFullScreen() || frame != target) {
                return;
            }
            enter(frame);
            break;
        case 31:
            if (frame != target) {
                return;
            }
            m_timer.stop();
            qInfo("PASS: fullscreen drag, three outputs, Shift outline, Escape, tile drop and re-entry");
            break;
        }
        ++m_step;
    }

    /**
     * @brief Request fullscreen through the same control as a user.
     * @param[in] frame Normal window containing the local video button.
     * @post Clicks the page for a video test or presses F11 for a whole window.
     */
    void enter(const QRectF &frame) const
    {
        if (m_video) {
            move(frame.center());
            button(PointerButtonState::Pressed);
            button(PointerButtonState::Released);
        } else {
            key(KEY_F11);
        }
    }

    const bool m_video = qEnvironmentVariable("KTILELOCK_VIDEO_TEST") == "1"; ///< Local video mode.
    const bool m_cross = qEnvironmentVariable("KTILELOCK_CROSS_TEST") == "1"; ///< Three outputs.
    QProcess m_other; ///< Second Wayland client holding keyboard focus.
    QPointer<Window> m_inactiveTarget; ///< Original client while focus is elsewhere.
    int m_inactiveStep = 0; ///< First drag, release, return drag and release.
    QTimer m_timer; ///< Allow real clients time to commit each configure.
    int m_step = 0; ///< Current action or pending assertion.
    QRectF m_original; ///< Initial normal frame.
    QRectF m_expected; ///< Expected final restore frame.
};

/// Guard the input fixture against loading in any normal desktop.
class ResizeFactory final : public PluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PluginFactory_iid FILE "resizeprobe.json")
    Q_INTERFACES(KWin::PluginFactory)
public:
    /**
     * @brief Require the test's private output and dedicated socket name.
     * @return A probe only when explicitly enabled in a virtual compositor.
     */
    std::unique_ptr<Plugin> create() const override
    {
        const auto args = QCoreApplication::arguments();
        if (!args.contains("--virtual") || !args.contains("ktilelock-resize-test")
            || qEnvironmentVariable("KTILELOCK_VIRTUAL_PROBE") != "1") {
            return {};
        }
        return std::make_unique<ResizeProbe>();
    }
};
}
#include "resizeprobe.moc"
