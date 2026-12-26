// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Exercise fullscreen transitions in an isolated Wayland session.
 */
#include "preferences.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QGuiApplication>
#include <QProcess>
#include <QResizeEvent>
#include <QScreen>
#include <QKeyEvent>
#include <QTimer>
#include <QRasterWindow>
#include <QPainter>

#include <cstdlib>
#include <functional>
#include <utility>
#include <vector>

/// Records intermediate client sizes so a correct final width cannot hide a flash.
class Probe final : public QRasterWindow
{
public:
    /**
     * @brief Show the probe and schedule one complete fullscreen regression run.
     * @pre No arguments. Call once in a private KWin session with a 5120-pixel-wide
     *      output, the plugin loaded and the KDE shortcut available over D-Bus.
     * @post Returns after starting a 400 ms timer. The queued steps check six
     *       window sizes and both modes. Success quits the event loop. Any failed
     *       requirement exits the process with a diagnostic.
     */
    void start()
    {
        resize(800, 480);
        show();
        if (qEnvironmentVariableIsSet("CHECK_RESIZE")) {
            return; // The compositor-side test drives F11 and the pointer.
        }
        if (qEnvironmentVariableIsSet("CHECK_WINDOWED")) {
            checkWindowed();
            runSteps();
            return;
        }
        if (qEnvironmentVariableIsSet("CHECK_CONFINED")) {
            // Confirm that the first request honors an app profile or a previous process.
            step([this] {
                m_screenWidth = screen()->geometry().width();
                m_expectedWidth = frameGeometry().width();
                m_peakWidth = 0;
                showFullScreen();
            });
            // Inspect every delivered width before ending the short probe.
            step([this] {
                require(visibility() == FullScreen && width() == m_expectedWidth
                            && m_peakWidth < m_screenWidth, "Initial confined mode was lost");
                qInfo("PASS: confined first entry for %s", qPrintable(QGuiApplication::desktopFileName()));
                QCoreApplication::quit();
            });
            runSteps();
            return;
        }
        // Read the virtual screen width, verify the fixture and request fullscreen.
        step([this] {
            m_screenWidth = screen()->geometry().width();
            require(m_screenWidth == 5120, "Unexpected virtual output");
            showFullScreen();
        });
        // Check that the first entry spans the monitor, then select confined mode.
        step([this] {
            require(width() == m_screenWidth, "Initial mode should use the whole output");
            toggle();
        });
        // The lock must leave keyboard focus intact through its hold and fade.
        for (int i = 0; i < 3; ++i) {
            step([this] { require(isActive(), "Lock indicator took keyboard focus"); });
        }
        // Verify the shortcut reduced the width, then return to windowed mode.
        step([this] {
            require(width() < m_screenWidth, "Shortcut did not confine the window");
            showNormal();
        });

        for (int i = 0; i < 6; ++i) {
            const int expected = 800 + 50 * i;
            // Request the captured client width at a fixed height of 480 logical pixels.
            step([this, expected] { resize(expected, 480); });
            // Check the captured width, save the actual frame width and reset the peak before entry.
            step([this, expected] {
                require(width() == expected, "Ordinary resizing was overridden");
                m_expectedWidth = frameGeometry().width();
                m_peakWidth = 0;
                showFullScreen();
            });
            // Check fullscreen state, peak and final width, then restore the window.
            step([this] {
                require(visibility() == FullScreen, "Client lost fullscreen state");
                require(m_peakWidth < m_screenWidth, "Monitor-sized frame leaked through");
                require(width() == m_expectedWidth, "Fullscreen used an outdated size");
                showNormal();
            });
        }

        // Re-enter fullscreen after the final resize to exercise the remembered mode.
        step([this] { showFullScreen(); });
        // Send the shortcut to select full-monitor mode for the next entry.
        step([this] { toggle(); });
        // Verify the client spans the display, then leave fullscreen.
        step([this] {
            require(width() == m_screenWidth, "Could not return to monitor mode");
            showNormal();
        });
        // Request fullscreen again without touching the mode shortcut.
        step([this] { showFullScreen(); });
        // Check that monitor mode persisted, then restore the window.
        step([this] {
            require(width() == m_screenWidth, "Monitor mode was forgotten");
            showNormal();
        });
        // Leave a confined choice for a second process with the same application ID.
        step([this] { showFullScreen(); });
        step([this] { toggle(); });
        // Report success and stop the Qt event loop.
        step([] {
            qInfo("PASS: native Wayland fullscreen, resize, peak width and mode memory");
            QCoreApplication::quit();
        });
        runSteps();
    }

private:
    /**
     * @brief Queue a lock and unlock before entering fullscreen each way.
     * @pre No arguments. Use an application ID starting in monitor mode.
     * @post Verifies unchanged normal geometry, focus, resizing, repeated
     *       confined entries and a return to monitor mode without a shortcut
     *       during fullscreen. Finishes with a rapid toggle and window close.
     */
    void checkWindowed()
    {
        step([this] {
            m_screenWidth = screen()->geometry().width();
            m_originalFrame = frameGeometry();
            m_peakWidth = 0;
            qInfo("WINDOWED_LOCK");
            toggle();
        });
        if (qEnvironmentVariableIsSet("CHECK_PROFILE_EDIT")) {
            step([this] { editOtherProfile(); });
        }
        for (int i = 0; i < 3; ++i) {
            step([this] {
                require(isActive() && visibility() == Windowed && frameGeometry() == m_originalFrame
                            && m_peakWidth == 0, "Lock changed the normal window");
            });
        }
        step([this] {
            qInfo("WINDOWED_RESIZE");
            resize(990, 520);
        });
        for (int i = 0; i < 2; ++i) {
            step([this] {
                require(width() == 990 && height() == 520, "Windowed resize was lost");
                m_expectedWidth = frameGeometry().width();
                m_peakWidth = 0;
                showFullScreen();
            });
            step([this] {
                require(visibility() == FullScreen && width() == m_expectedWidth
                            && m_peakWidth < m_screenWidth, "Preselected lock did not confine fullscreen");
                showNormal();
            });
        }
        step([this] {
            m_originalFrame = frameGeometry();
            m_peakWidth = 0;
            qInfo("WINDOWED_UNLOCK");
            toggle();
        });
        step([this] {
            require(isActive() && visibility() == Windowed && frameGeometry() == m_originalFrame
                        && m_peakWidth == 0, "Unlock changed the normal window");
            qInfo("WINDOWED_MONITOR");
            showFullScreen();
        });
        step([this] {
            require(visibility() == FullScreen && width() == m_screenWidth, "Preselected unlock failed");
            showNormal();
        });
        step([this] { toggle(); });
        step([this] { toggle(); });
        step([] {
            qInfo("PASS: windowed lock, focus, ordinary resize, repeated fullscreen and unlock");
            QCoreApplication::quit();
        });
    }

    /**
     * @brief Simulate Apply for a different application after a manual lock.
     * @pre The isolated compositor has loaded a monitor-mode profile for this client.
     * @post Adds one unrelated profile and signals KWin. Refuses to touch
     *       settings outside the temporary test home.
     */
    void editOtherProfile() const
    {
        using TileFullscreen::Preferences;
        require(qEnvironmentVariable("WAYLAND_DISPLAY") == "tile-test"
                    && Preferences::path() == QDir::homePath() + "/config/tilefullscreenrc",
                "Profile test requires a private session");
        auto policy = Preferences::load();
        require(!policy.saved.contains("org.example.windowed"), "Profile unexpectedly saved history");
        policy.profiles.insert("org.example.other", true);
        require(policy.save(), "Could not save unrelated profile");
        require(QDBusConnection::sessionBus().send(QDBusMessage::createSignal(
                    "/TileFullscreen", "org.kde.TileFullscreen", "PreferencesChanged")),
                "Could not signal the profile change");
    }

    /**
     * @brief Dispatch the queued test actions on a fixed timer.
     * @post One action runs per tick until the last one exits the application.
     */
    void runSteps()
    {
        // Use the current step index to run one callback and advance to the next.
        connect(&m_timer, &QTimer::timeout, this, [this] { m_steps.at(m_index++)(); });
        m_timer.start(400);
    }

protected:
    /**
     * @brief Respond to F11 as a browser would in the isolated drag test.
     * @param[in] event Key press delivered by the virtual compositor.
     * @post Switches fullscreen on F11. Reports any leaked cancellation key.
     */
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_F11) {
            visibility() == FullScreen ? showNormal() : showFullScreen();
        } else if (event->key() == Qt::Key_Escape) {
            qWarning("Unexpected resize cancellation key");
        }
    }

    /**
     * @brief Count client clicks separately from compositor resize presses.
     * @param[in] event Button event in client coordinates.
     * @post Prints one marker per client press for the private test runner.
     */
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            qInfo("Client left press");
        } else if (event->button() == Qt::RightButton) {
            qInfo("Client right press");
        }
    }

    /**
     * @brief Paint a visible surface so the compositor can map the probe.
     * @par Input
     * Qt-owned paint notification. The dirty region is ignored
     * because the probe repaints its entire client area.
     * @post The client area is filled with black. No size measurements change.
     */
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(QRect(QPoint(), size()), Qt::black);
    }

    /**
     * @brief Include every delivered client size in the current peak measurement.
     * @param[in] event Non-null Qt resize event carrying the new logical size.
     * @post The peak width is the maximum observed since the last reset, including
     *       transient sizes that disappear before the next timer tick.
     */
    void resizeEvent(QResizeEvent *event) override
    {
        m_peakWidth = qMax(m_peakWidth, event->size().width());
    }

private:
    /**
     * @brief Append an action to the timer-driven test sequence.
     * @param[in] callback Callable taking no arguments and returning no value.
     *                     Its captures must remain valid until the step runs.
     * @post Stores the callable in execution order without invoking it.
     */
    void step(std::function<void()> callback)
    {
        m_steps.push_back(std::move(callback));
    }

    /**
     * @brief Stop the test at the first failed expectation.
     * @param[in] passed True when the observed state matches the expectation.
     * @param[in] message Null-terminated explanation to print on failure.
     * @post Returns normally on success. On failure, logs the step number, actual
     *       width, expected frame width and peak width, then exits with EXIT_FAILURE.
     */
    void require(bool passed, const char *message) const
    {
        if (!passed) {
            qCritical("Step %zu: %s (width %d, expected frame %d, peak %d)",
                      m_index, message, width(), m_expectedWidth, m_peakWidth);
            std::exit(EXIT_FAILURE);
        }
    }

    /**
     * @brief Invoke the same KDE shortcut action that handles Meta+F11.
     * @pre No arguments. The probe must be active in the isolated D-Bus session.
     * @post Returns after qdbus6 succeeds. The next step checks the resulting size.
     *       Loss of focus or a failed command terminates the test.
     */
    void toggle() const
    {
        require(isActive(), "Test window lost focus");
        const int status = QProcess::execute("qdbus6", {"org.kde.kglobalaccel", "/component/kwin",
            "org.kde.kglobalaccel.Component.invokeShortcut", "FullscreenPrevious"});
        require(status == 0, "KDE shortcut invocation failed");
    }

    /// Separates test actions so the compositor can acknowledge size changes.
    QTimer m_timer;
    /// Ordered actions and assertions for one test run.
    std::vector<std::function<void()>> m_steps;
    /// Zero-based index of the next action, incremented before invocation.
    std::size_t m_index = 0;
    /// Virtual output width in logical pixels, used to detect transient expansion.
    int m_screenWidth = 0;
    /// Window frame width captured immediately before a confined entry.
    int m_expectedWidth = 0;
    /// Largest client width delivered since the most recent measurement reset.
    int m_peakWidth = 0;
    QRect m_originalFrame; ///< Normal frame before a windowed shortcut press.
};

/**
 * @brief Run the native Wayland probe until the final step quits Qt.
 * @param[in,out] argc Argument count. Qt may consume its own options.
 * @param[in,out] argv Process argument vector, kept alive for the Qt event loop.
 * @return Qt's event-loop exit code, normally zero. Failed expectations
 *         terminate the process before the event loop returns.
 */
int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setDesktopFileName(qEnvironmentVariable("PROBE_APP", "org.example.tilehistory"));
    Probe window;
    window.start();
    return app.exec();
}
