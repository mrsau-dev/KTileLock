// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief User preferences and persisted per-application fullscreen choices.
 */
#pragma once

#include <QMap>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace TileFullscreen
{
/// Shared policy. A true mode selects the window frame, false selects the monitor.
struct Preferences
{
    QString shortcut = "Meta+F11"; ///< Portable key combination for manual switching.
    bool confined = false; ///< Initial mode for an unknown application.
    bool remember = true; ///< Keep each window's explicit choice while it exists.
    bool followTiles = true; ///< Consult the active desktop layout for missing frames.
    bool moveLocked = true; ///< Extend KDE’s move gesture to confined fullscreen.
    bool resizeLocked = true; ///< Allow border drags only in confined fullscreen.
    bool showLock = true; ///< Show lock and unlock feedback inside the window.
    bool notify = false; ///< Show the Plasma overlay after a manual switch.
    bool persist = true; ///< Reuse choices across application and session restarts.
    QMap<QString, bool> profiles; ///< Explicit startup modes override history.
    QMap<QString, bool> saved; ///< Normalized IDs only, never titles or URLs.

    /**
     * @brief Locate this account's settings without depending on the host application.
     * @return Absolute path shared by KWin and the settings module.
     */
    static QString path()
    {
        return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
            + QStringLiteral("/tilefullscreenrc");
    }

    /**
     * @brief Normalize a Wayland app ID or a desktop file name.
     * @param[in] id Application identity from KWin or the profile editor.
     * @return Case-folded base name without the optional .desktop suffix.
     */
    static QString key(QString id)
    {
        id = id.section('/', -1).trimmed().toCaseFolded();
        if (id.endsWith(".desktop")) {
            id.chop(8);
        }
        return id;
    }

    /**
     * @brief Read a mode table without treating application IDs as key paths.
     * @param[in,out] file Open settings, positioned outside any group.
     * @param[in] group Section containing percent-encoded application IDs.
     * @return Decoded table. Missing groups yield an empty map.
     */
    static QMap<QString, bool> modes(QSettings &file, const QString &group)
    {
        QMap<QString, bool> result;
        file.beginGroup(group);
        for (const auto &name : file.childKeys()) {
            result.insert(QUrl::fromPercentEncoding(name.toUtf8()), file.value(name).toBool());
        }
        file.endGroup();
        return result;
    }

    /**
     * @brief Refresh the in-memory policy from the user's configuration.
     * @return A snapshot with defaults for any missing settings.
     */
    static Preferences load()
    {
        QSettings file(path(), QSettings::IniFormat);
        Preferences result;
        result.shortcut = file.value("General/Shortcut", result.shortcut).toString();
        result.confined = file.value("General/Confined", result.confined).toBool();
        result.remember = file.value("General/Remember", result.remember).toBool();
        result.followTiles = file.value("General/FollowTiles", result.followTiles).toBool();
        result.moveLocked = file.value("General/MoveLocked", result.moveLocked).toBool();
        result.resizeLocked = file.value("General/ResizeLocked", result.resizeLocked).toBool();
        result.showLock = file.value("General/ShowLock", result.showLock).toBool();
        result.notify = file.value("General/Notify", result.notify).toBool();
        result.persist = file.value("General/Persist", result.persist).toBool();
        result.profiles = modes(file, "Profiles");
        result.saved = modes(file, "Saved");
        return result;
    }

    /**
     * @brief Write preferences without replacing other windows' recent choices.
     * @param[in] clearHistory Remove all previously saved modes when true.
     * @return True when the atomic settings update was flushed successfully.
     */
    bool save(bool clearHistory = false) const
    {
        QSettings file(path(), QSettings::IniFormat);
        file.setValue("General/Shortcut", shortcut);
        file.setValue("General/Confined", confined);
        file.setValue("General/Remember", remember);
        file.setValue("General/FollowTiles", followTiles);
        file.setValue("General/MoveLocked", moveLocked);
        file.setValue("General/ResizeLocked", resizeLocked);
        file.setValue("General/ShowLock", showLock);
        file.setValue("General/Notify", notify);
        file.setValue("General/Persist", persist);
        file.remove("Profiles");
        for (auto it = profiles.cbegin(); it != profiles.cend(); ++it) {
            file.setValue("Profiles/" + QUrl::toPercentEncoding(it.key()), it.value());
        }
        if (clearHistory) {
            file.remove("Saved");
        }
        file.sync();
        return file.status() == QSettings::NoError;
    }

    /**
     * @brief Choose the initial mode of a window.
     * @param[in] id Normalized application identity, possibly empty.
     * @return An explicit profile, then enabled history, then the default.
     */
    bool initial(const QString &id) const
    {
        const auto profile = profiles.constFind(id);
        if (profile != profiles.cend()) {
            return profile.value();
        }
        return remember && persist ? saved.value(id, confined) : confined;
    }

    /**
     * @brief Record a manual toggle for future windows of this application.
     * @param[in] id Normalized application identity. Anonymous clients are skipped.
     * @param[in] mode True for windowed fullscreen.
     * @post Only an enabled, named application's entry changes on disk.
     */
    void record(const QString &id, bool mode)
    {
        if (!remember || !persist || id.isEmpty() || profiles.contains(id)) {
            return;
        }
        saved.insert(id, mode);
        QSettings file(path(), QSettings::IniFormat);
        file.setValue("Saved/" + QUrl::toPercentEncoding(id), mode);
    }
};
}
