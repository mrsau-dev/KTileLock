// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Connect KWin fullscreen requests and the KDE shortcut to per-window controllers.
 */
#include "geometry.h"
#include "preferences.h"
#include "lockindicator.h"
#include "dragfilter.h"
#include <scene/windowitem.h>

#include <plugin.h>
#include <window.h>
#include <tiles/customtile.h>
#include <workspace.h>

#include <KGlobalAccel>
#include <QAction>
#include <QCursor>
#include <QHash>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QScopedValueRollback>
#include <utility>

namespace TileFullscreen
{
using KWin::Window;
Q_LOGGING_CATEGORY(indicatorLog, "ktilelock.indicator", QtWarningMsg)

/// Owns one window’s mode and signal connections until removal or plugin unload.
class Controller final : public QObject
{
public:
    /**
     * @brief Start tracking a normal window using the current policy.
     * @param[in] window Non-null KWin window. KWin owns it for the controller's lifetime.
     * @param[in] preferences Shared policy owned by the plugin.
     * @param[in] drag Shared pointer filter identifying deliberate output crossings.
     * @param[in] parent Plugin that owns and destroys this controller.
     * @post The first usable frame is cached if available. Geometry and fullscreen
     *       changes are connected without changing the window's current size.
     */
    Controller(Window *window, Preferences &preferences, const DragFilter &drag, QObject *parent)
        : QObject(parent)
        , m_window(window)
        , m_preferences(preferences)
        , m_drag(drag)
    {
        resetMode();
        remember();
        connect(window, &Window::frameGeometryChanged, this, &Controller::remember);
        connect(window, &Window::frameGeometryChanged, this, &Controller::confirmLock);
        connect(window, &Window::frameGeometryAboutToChange, this, &Controller::onRequest);
        /**
         * @brief Record an explicit drop, which may span two screens.
         * @pre KWin has updated its restore frame during button release.
         * @post Only placements committed by our drag gestures bypass the
         *       single-output clamp on the next fullscreen entry.
         */
        connect(window, &Window::fullscreenGeometryRestoreChanged, this, [this] {
            if (m_drag.dragging(m_window)) {
                m_drop = m_window->fullscreenGeometryRestore();
            }
        });
        // Revert to normal placement if the screens themselves change.
        connect(KWin::workspace(), &KWin::Workspace::outputsChanged, this, [this] { m_drop = {}; });
        /**
         * @brief Handle clients that commit fullscreen without a pending resize.
         * @pre KWin has signalled a state change for the tracked window. No arguments.
         * @post Rechecks the confined frame only if fullscreen is still requested
         *       and active. Exiting fullscreen leaves placement to KWin.
         */
        connect(window, &Window::fullScreenChanged, this, [this] {
            if (!m_window->isFullScreen() && (!m_preferences.remember || m_resetOnExit)) {
                resetMode();
            }
            // Clients that commit immediately can skip the pending state.
            if (m_confined && m_window->isFullScreen() && m_window->isRequestedFullScreen()) {
                apply();
            }
            updateIndicator(Feedback::FullscreenChange);
        });
    }

    /**
     * @brief Toggle the active window's fullscreen policy before or during playback.
     * @pre No arguments. The requested and committed states must agree.
     * @post A normal window keeps its geometry. An active fullscreen client is
     *       resized immediately. A transition in progress ignores the shortcut.
     */
    void toggle()
    {
        const bool fullscreen = m_window->isFullScreen();
        if (fullscreen != m_window->isRequestedFullScreen()) {
            return;
        }
        m_confined = !m_confined;
        m_preferences.record(applicationId(), m_confined);
        if (fullscreen) {
            apply();
        }
        updateIndicator(Feedback::Shortcut);
        if (m_preferences.notify) {
            auto message = QDBusMessage::createMethodCall("org.kde.plasmashell",
                "/org/kde/osdService", "org.kde.osdService", "showText");
            message << QStringLiteral("preferences-system-windows")
                    << (m_confined ? tr("Fullscreen locked to this window") : tr("Fullscreen unlocked"));
            QDBusConnection::sessionBus().send(message);
        }
    }

    /**
     * @brief Select the default for the current application.
     * @post Reinitializes this window's mode without moving it.
     */
    void resetMode()
    {
        m_resetOnExit = m_window->isFullScreen() || m_window->isRequestedFullScreen();
        if (!m_resetOnExit) {
            m_confined = m_preferences.initial(applicationId());
        }
    }

    /**
     * @brief Apply a settings change only where the effective mode changed.
     * @param[in] previous Policy before the settings module applied its edits.
     * @post Unrelated profile edits preserve window-specific overrides. A
     *       changed startup mode takes effect after an active fullscreen ends.
     */
    void refreshPolicy(const Preferences &previous)
    {
        if (!m_preferences.showLock) {
            cancelIndicator();
        }
        const auto id = applicationId();
        if (previous.remember != m_preferences.remember
            || previous.initial(id) != m_preferences.initial(id)) {
            resetMode();
        }
    }

    /**
     * @brief Discard pending and visible feedback. No input arguments.
     * @post A later geometry change cannot show an obsolete lock.
     */
    void cancelIndicator()
    {
        m_pendingLock = false;
        m_indicator.reset();
    }

    /**
     * @brief Check the current mode without touching window geometry.
     * @return True only for stable confined fullscreen on a live window.
     */
    bool isConfinedFullscreen() const
    {
        return m_confined && m_window->isFullScreen()
            && m_window->isRequestedFullScreen() && !m_window->isDeleted();
    }

private:
    /// Automatic entry confirms a lock. Only explicit shortcuts show an unlock.
    enum class Feedback { Shortcut, FullscreenChange };

    /**
     * @brief Replace any stale badge when the user or client changes modes.
     * @param[in] reason Shortcut press or fullscreen state transition.
     * @post Shows the result immediately except when waiting for a smaller
     *       fullscreen frame. Automatic exits and monitor entries stay silent.
     */
    void updateIndicator(Feedback reason)
    {
        cancelIndicator();
        if (!m_preferences.showLock) {
            return;
        }
        if (m_window->isFullScreen() && m_window->isRequestedFullScreen() && m_confined) {
            m_pendingLock = true;
            confirmLock();
        } else if (reason == Feedback::Shortcut) {
            showIndicator();
        }
    }

    /**
     * @brief Draw the current policy inside the window, including before fullscreen.
     * @pre No arguments. The caller checked the user's feedback preference.
     * @post Shows a closed or open padlock. A missing scene has no effect.
     */
    void showIndicator()
    {
        if (auto *item = m_window->windowItem()) {
            m_indicator = std::make_unique<LockIndicator>();
            m_indicator->show(item->windowContainer(), m_confined);
        }
    }

    /**
     * @brief Wait for the Wayland client to leave monitor-sized fullscreen.
     * @post Shows at most one indicator per lock, inside the committed window.
     *       A pending resize or missing scene cannot trigger a monitor-wide flash.
     */
    void confirmLock()
    {
        if (!m_pendingLock || !m_window->isFullScreen() || !m_window->isRequestedFullScreen()) {
            return;
        }
        if (!m_window->windowItem() || !usable(m_window->frameGeometry(), output())) {
            return;
        }
        m_pendingLock = false;
        showIndicator();
    }

    /**
     * @brief Identify the window independently of its title.
     * @return Normalized resource class or desktop ID, empty for unknown clients.
     */
    QString applicationId() const
    {
        const auto id = m_window->resourceClass();
        return Preferences::key(id.isEmpty() ? m_window->desktopFileName() : id);
    }

    /**
     * @brief Look up the full display area for the tracked window.
     * @pre No arguments. The KWin workspace and tracked window must still exist.
     * @return Global logical bounds of the window's current output, including
     *         space normally reserved for panels.
     */
    QRectF output() const
    {
        auto *destination = m_window->isRequestedFullScreen()
            ? m_window->moveResizeOutput() : m_window->output();
        if (!destination) {
            return {};
        }
        return KWin::workspace()->clientArea(KWin::FullScreenArea, m_window, destination);
    }

    /**
     * @brief Capture the frame for a future confined fullscreen request.
     * @pre No arguments. Reads the tracked window's frame and fullscreen flags.
     * @post Updates the cached frame only for a usable windowed rectangle.
     *       Pending and active fullscreen frames cannot overwrite the cache.
     */
    void remember()
    {
        if (m_window->isFullScreen() || m_window->isRequestedFullScreen()) {
            return;
        }
        const QRectF frame = m_window->frameGeometry();
        const auto area = output();
        if (usable(frame, area)) {
            m_sourceArea = area;
            m_previous = frame;
        }
    }

    /**
     * @brief Intercept a pending fullscreen entry before the client receives its size.
     * @pre No arguments. Called by KWin before a frame geometry change.
     * @post Applies the confined frame only while fullscreen is requested but
     *       not yet active. Ordinary resizes, exits and nested calls do nothing.
     */
    void onRequest()
    {
        const bool switchingOutputs = m_window->moveResizeOutput() != m_window->output();
        // The drag already supplied the exact global position. Projecting the
        // original restore frame here would pull it back to the previous tile.
        if (!m_confined || m_applying || m_drag.dragging(m_window)
            || (m_window->isFullScreen() && !switchingOutputs)
            || !m_window->isRequestedFullScreen()) {
            return;
        }

        // The Wayland configure timer can fire before a queued callback.
        // Update the pending frame synchronously. moveResize emits this same
        // signal, so apply() guards the nested call until it returns.
        apply();
    }

    /**
     * @brief Resolve the active desktop layout when the restore rectangle is lost.
     * @param[in] area Destination output in global logical coordinates.
     * @return Saved frame, live tile, proportional previous frame or a pointer third.
     */
    QRectF targetFrame(const QRectF &area) const
    {
        const QRectF restore = m_window->fullscreenGeometryRestore();
        if (restore == m_drop && area.intersects(restore)) {
            return restore;
        }
        const QRectF previous = project(m_previous, m_sourceArea, area);
        const auto *cursors = KWin::Cursors::self();
        const QPointF mouse = cursors && cursors->mouse() ? cursors->mouse()->pos() : QCursor::pos();
        // A keyboard move leaves the pointer on the old screen. Use the projected
        // frame center to choose the corresponding tile on the receiving output.
        const QPointF point = usable(previous, area) ? previous.center()
            : (area.contains(mouse) ? mouse : area.center());
        if (m_preferences.followTiles && !usable(restore, area)
            && (!usable(previous, area) || m_sourceArea != area)) {
            auto *output = m_window->moveResizeOutput();
            const auto *root = output ? KWin::workspace()->rootTile(output) : nullptr;
            // Resolve tiles on demand. Editing Meta+T can invalidate a cached tile pointer.
            if (root) {
                const auto *tile = root->pick(point);
                if (tile && tile != root && usable(tile->windowGeometry(), area)) {
                    return confinedRect(area, tile->windowGeometry(), previous, point.x());
                }
            }
        }
        return confinedRect(area, restore, previous, point.x());
    }

    /**
     * @brief Translate the selected mode into a KWin geometry request.
     * @pre No arguments. Reads the current output, mode, restore frame and cache.
     *       The pointer position breaks the tie when no saved size is usable.
     * @post Requests a move and resize only if the pending frame differs from
     *       the target. Invalid outputs and reentrant calls leave geometry alone.
     *       The client may acknowledge the requested size asynchronously.
     */
    void apply()
    {
        const QRectF area = output();
        if (m_applying || !area.isValid()) {
            return;
        }
        const QRectF target = m_confined ? targetFrame(area) : area;
        if (QRectF(m_window->moveResizeGeometry()) != target) {
            QScopedValueRollback guard(m_applying, true);
            m_window->moveResize(target);
        }
    }

    /// KWin-owned window observed until the workspace removes it.
    Window *const m_window;
    Preferences &m_preferences; ///< Shared policy, valid throughout the controller lifetime.
    const DragFilter &m_drag; ///< Distinguish pointer drags from KWin output changes.
    /// Last usable windowed frame, empty until one has been observed.
    QRectF m_previous;
    QRectF m_drop; ///< Last explicit placement, possibly spanning two outputs.
    QRectF m_sourceArea; ///< Output bounds associated with the cached frame.
    /// True for confined mode. Initialized independently for each window.
    bool m_confined = false;
    bool m_resetOnExit = false; ///< Defer policy changes until an active video exits.
    /// Recursion guard set only during the synchronous moveResize call.
    bool m_applying = false;
    bool m_pendingLock = false; ///< Wait for a committed confined frame.
    std::unique_ptr<LockIndicator> m_indicator; ///< Current lock or unlock feedback.
};

/**
 * @brief Own the window controllers and register the fullscreen shortcut.
 */
class Plugin final : public KWin::Plugin
{
    Q_OBJECT
public:
    /**
     * @brief Register existing windows and subscribe to workspace changes.
     * @pre No arguments. Factory::create() has verified that a workspace exists.
     * @post Normal windows have independent controllers. The plugin requests
     *       Meta+F11 as the default binding under the existing shortcut identifier.
     */
    Plugin()
    {
        auto *ws = KWin::workspace();
        /**
         * @brief Attach a controller to a new or already open window.
         * @param[in] window Non-null window supplied by the workspace.
         * @post Adds one controller for an untracked normal window. Ignores duplicates
         *       and special windows such as panels.
         */
        const auto track = [this](Window *window) {
            if (window->isNormalWindow() && !m_controllers.contains(window)) {
                m_controllers.insert(window, new Controller(window, m_preferences, m_drag, this));
                // A fullscreen transition ends a grab. A drag may change outputs.
                const auto endDrag = [this, window] { m_drag.forget(window); };
                connect(window, &Window::fullScreenChanged, this, endDrag);
                connect(window, &Window::outputChanged, this, [this, window] {
                    if (!m_drag.dragging(window)) {
                        m_drag.forget(window);
                    }
                });
            }
        };
        connect(ws, &KWin::Workspace::windowAdded, this, track);
        /**
         * @brief Release per-window state when KWin removes a window.
         * @param[in] window Window being removed, used only as the lookup key.
         * @post Removes and deletes its controller if one exists. KWin owns the window.
         */
        connect(ws, &KWin::Workspace::windowRemoved, this, [this](Window *window) {
            m_drag.forget(window);
            delete m_controllers.take(window);
        });
        for (Window *window : ws->windows()) {
            track(window);
        }

        // Keep the shortcut identifier used by the original script so custom
        // bindings survive migration. Only one implementation should be enabled.
        m_action = new QAction(tr("KTileLock – Switch fullscreen mode"), this);
        m_action->setObjectName(QStringLiteral("FullscreenPrevious"));
        /**
         * @brief Route a shortcut press to the focused window.
         * @pre No arguments. Looks up the active window at the time of the press.
         * @post Delegates to Controller::toggle() if tracked. No other window changes.
         */
        connect(m_action, &QAction::triggered, this, [this, ws] {
            if (auto *controller = m_controllers.value(ws->activeWindow())) {
                m_drag.reset();
                controller->toggle();
            }
        });
        const QList<QKeySequence> keys{QKeySequence(Qt::META | Qt::Key_F11)};
        KGlobalAccel::self()->setDefaultShortcut(m_action, keys);
        const auto key = QKeySequence::fromString(m_preferences.shortcut, QKeySequence::PortableText);
        KGlobalAccel::self()->setShortcut(m_action, key.isEmpty() ? keys : QList<QKeySequence>{key});
        QDBusConnection::sessionBus().connect({}, "/TileFullscreen", "org.kde.TileFullscreen",
                                               "PreferencesChanged", this, SLOT(reload()));
        // The installed file can change while KWin keeps running this build.
        // Only the explicitly scriptable version query is exposed on the bus.
        QDBusConnection::sessionBus().registerObject("/KTileLock", "org.kde.KTileLock", this,
                                                     QDBusConnection::ExportScriptableSlots);
    }

public Q_SLOTS:
    /**
     * @brief Identify the plugin currently loaded in this compositor.
     * @return Build version embedded at compile time, independent of disk state.
     */
    Q_SCRIPTABLE QString version() const
    {
        return QStringLiteral(KTILELOCK_VERSION);
    }

private Q_SLOTS:
    /**
     * @brief Respond to Apply in the settings module.
     * @post Refreshes cached preferences. Existing videos continue until exit.
     *       KDE retains the existing binding when it detects a conflict.
     */
    void reload()
    {
        const Preferences next = Preferences::load();
        const auto key = QKeySequence::fromString(next.shortcut, QKeySequence::PortableText);
        auto *accel = KGlobalAccel::self();
        if (!key.isEmpty() && !accel->shortcut(m_action).contains(key)
            && KGlobalAccel::isGlobalShortcutAvailable(key)) {
            accel->setShortcut(m_action, {key}, KGlobalAccel::NoAutoloading);
        }
        if (next.moveLocked != m_preferences.moveLocked || next.resizeLocked != m_preferences.resizeLocked) {
            m_drag.reset();
        }
        const auto previous = std::exchange(m_preferences, next);
        for (auto *controller : std::as_const(m_controllers)) {
            controller->refreshPolicy(previous);
        }
    }

private:
    QAction *m_action; ///< Shortcut owned by the plugin.
    Preferences m_preferences = Preferences::load(); ///< Cached outside the resize path.
    /// Controllers owned by this plugin, indexed by the windows they observe.
    QHash<Window *, Controller *> m_controllers;
    /// Ignore panels, untracked windows and fullscreen requests still in flight.
    DragFilter m_drag{[this](Window *window, DragMode mode) {
        const auto *controller = m_controllers.value(window);
        const bool enabled = mode == DragMode::Move ? m_preferences.moveLocked : m_preferences.resizeLocked;
        return enabled && controller && controller->isConfinedFullscreen();
    }};
};

/**
 * @brief Expose the versioned plugin entry point expected by KWin.
 */
class Factory final : public KWin::PluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PluginFactory_iid FILE "metadata.json")
    Q_INTERFACES(KWin::PluginFactory)

public:
    /**
     * @brief Construct the plugin only when KWin can supply a workspace.
     * @pre No arguments. Called by the KWin plugin loader.
     * @return Exclusive ownership of the new plugin, or an empty pointer when
     *         the workspace is unavailable. No shortcut is registered on failure.
     */
    std::unique_ptr<KWin::Plugin> create() const override
    {
        if (!KWin::workspace()) {
            return {};
        }
        return std::make_unique<Plugin>();
    }
};
}

#include "plugin.moc"
