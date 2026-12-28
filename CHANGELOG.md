# Changelog

[VERSION](VERSION) contains the current release number. Each release has a matching Git tag with a leading `v`. Changes made before the first public release are grouped into the initial entry.

## 0.4.2

- Fix a jump to the left edge when dragging a locked fullscreen window while another window has focus. Meta + left-drag and Meta + right-drag now move the window under the pointer without taking keyboard focus.

## 0.4.1

- Install or update with one permanent link to the latest stable release. Keep version-specific downloads available and publish both setup scripts with each stable tag.
- Report upgrades, rebuild the same version after KWin changes and stop before replacing a newer package. Keep removal prompts interactive when using the download command.
- Show the version running in KWin alongside the installed version in `ktilelock status`. Explain when signing back in is needed.
- Keep a window’s manual lock when a different app’s profile changes.
- Cancel a pending drag preview if the mouse button is already up when motion resumes. Read each tile’s geometry once per preview.
- Detect missing or invalid version files and check saved KDE switches before requesting package removal.

## 0.4.0

- Hold Shift during a locked fullscreen move to preview the KDE tile under the pointer. Release the mouse to fit the window to that tile, or release Shift to continue moving freely.

## 0.3.1

- Fix locked fullscreen dragging with Meta + right mouse button. Keep ordinary right-clicks available to the app.
- Let moves cross monitor edges in either direction. Keep the pointer anchored to the frame and save the new position on release.
- Preserve a drop across two screens on fullscreen re-entry and allow resizing from a visible edge on either monitor.

## 0.3.0

- Move a locked fullscreen window with KDE’s window move gesture (normally Meta + left-drag). Release to keep the position, or press Esc to cancel.
- Enable or disable moving separately from edge resizing in System Settings.

## 0.2.0

- Drag a locked fullscreen window by an edge or corner to resize it. The new frame is reused when leaving fullscreen.
- Turn edge resizing off in System Settings if an application needs the entire window for input.

## 0.1.0

- Use Meta + F11 before fullscreen to lock or unlock the active window without moving or resizing it. The same shortcut still switches modes while fullscreen.
- Show a closed padlock for a lock and an open padlock for an unlock. Both respect the padlock setting.

## 0.0.3

- Show a centered padlock for 800 ms and fade it out over 200 ms when fullscreen locks to a window. Turn it off from the KTileLock settings page.
- Install both native modules through a local Debian package. KDE uses its standard directories, independent of changes to `QT_PLUGIN_PATH`.
- Installation now needs administrator authentication. Enable or disable the plugin per account. Use `ktilelock uninstall` for computer-wide removal.
- Back up earlier per-user installations and retire their KWin service override and launcher copies. Preserve user settings and other plugins.

## 0.0.2

- The installer and README now give the same KTileLock removal command, `~/.local/lib/ktilelock/uninstall.sh`.
- Upgrades move the managed installation to the new folder while retaining preferences, shortcuts and the previous build. New downloads use the KTileLock cache.
- Keep unrelated KDE launcher warnings, package download lists and test application names out of successful setup output. Report menu refresh failures and warnings about KTileLock’s own launchers.
- Show **KTileLock – Switch fullscreen mode** in KDE’s shortcut list. Existing key bindings keep working.
- Restore managed files and KWin settings if installation fails during setup. Respect later changes to plugin switches on upgrades and refuse redirected installation directories.
- Detect missing binaries and a missing uninstaller when checking installation status.

## 0.0.1

- Install or update from one terminal command. The installer downloads this release, checks for Plasma Wayland and asks before installing missing tools with APT.
- Remove KTileLock offline with one command. Preferences and application profiles stay on disk.
- Fix intermittent installation failures when KDE background services write to the temporary test directory during cleanup.
- Explain setup, first use and removal in the [beginner guide](README.md#install).

## 0.0.0

**KTileLock · Initial public release** · KDE Plasma Wayland · Tested with KWin 6.6.7

### Included

| Area | What you can do |
| --- | --- |
| Fullscreen | Press **Meta+F11** during fullscreen to switch between the previous window frame and the whole monitor. |
| Multiple windows | Keep two browser videos fullscreen in separate tiles and exit either independently. |
| Mode memory | Keep a separate choice for each open window and optionally reuse the last choice when reopening an application. |
| Profiles | Choose a starting mode by application ID. A profile takes priority over history. |
| Placement | Use live KDE tiles when a previous frame is unavailable, or move a confined window between monitors. |
| Settings | Change the shortcut, default mode and optional Plasma notifications inside **System Settings → Window Management → KTileLock**. |
| Maintenance | Check KWin compatibility, build and test an upgrade, restore a compatible previous binary or disable the plugin. |

### Known limits

- Native KWin plugins must match the running KWin version. Rebuild after KWin upgrades.
- XWayland, games, and players that create a separate fullscreen window may behave differently.
- The plugin controls live fullscreen placement. It does not reopen applications or restore a previous desktop session.
- Monitor transfer tests used virtual outputs. Testing with different physical displays and scaling settings is welcome.
