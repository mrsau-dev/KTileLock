# KTileLock

Keep a fullscreen video inside its window on **KDE Plasma Wayland**. Put a browser on the left of an ultrawide display, keep your editor in the middle, and leave documentation open on the right.

[Current version](VERSION) · [What changed](CHANGELOG.md) · [Build and test](CONTRIBUTING.md) · [License](LICENSE)

## How it works

1. Place a window where you want to watch, using a KDE tile or a manual resize.
2. Enter fullscreen with the application's usual button.
3. Press **Meta + F11** to bring the fullscreen content back into the previous frame.
4. Enter fullscreen again in that window. KTileLock remembers your choice.
5. Press **Meta + F11** again while fullscreen to use the whole monitor.

### Use two fullscreen windows at once

Place two separate browser windows in different parts of your screen. Hold **Shift** while dragging each one into a KDE tile, or resize them yourself. In each window, use **F11** for browser fullscreen or the video player's fullscreen button for just the video. Press **Meta + F11** in any fullscreen window that takes over the monitor. Each window can exit fullscreen independently.

We tested this with Chrome and Brave on one virtual ultrawide display. Sites may pause playback when they lose focus.

The shortcut has no effect outside fullscreen. Use the application's usual control to exit. No browser extension is required.

```text
Window-sized fullscreen                    Full-monitor fullscreen
┌──────────┬───────────┬──────────┐        ┌─────────────────────────────────┐
│          │           │          │        │                                 │
│  Video   │  Editor   │   Docs   │   ↔    │              Video              │
│          │           │          │        │                                 │
└──────────┴───────────┴──────────┘        └─────────────────────────────────┘
```

## Compatibility

| Component | Support |
| --- | --- |
| Desktop | Kubuntu on KDE Plasma Wayland, tested with KWin 6.6.7 |
| Applications | Native Wayland windows, including tests with Brave and Qt |
| Displays | Single ultrawide display and virtual multi-monitor tests |
| Build | C++20, Qt 6 and KDE Frameworks 6, Debian multiarch layout |

**Check your KWin version before installing.** This native plugin runs inside the compositor. It must be rebuilt for each KWin version. The installer checks the build stamp and the upgrade helper stops on unsupported header combinations. Save your work before changing compositor plugins.

XWayland, games and players that create separate windows can behave differently. A website's own theater mode might never request desktop fullscreen. This plugin does not reopen applications or manage login sessions.

## Install

From a checkout of this project, run the following commands as your desktop user. The helper uses APT to download development files into a local cache if needed. It does not install system packages.

```bash
dpkg-query -W kwin-wayland libkwin6
./upgrade.sh
```

You need a working Plasma Wayland session managed by systemd, matching Kubuntu package repositories, GNU Make, g++, Qt 6 Wayland support, qdbus6, dbus-run-session, KDE System Settings, kstart, kbuildsycoca6, KDE configuration tools and desktop-file-validate. See [build instructions](CONTRIBUTING.md) for a manual build or a private SDK.

The helper builds both modules and runs the unit and isolated desktop tests before staging the files. **Sign out and back in once** after installation. The installer never restarts the desktop for you.

To verify the active plugin, look for `tilefullscreen` in the output of

```bash
qdbus6 org.kde.KWin /Plugins org.freedesktop.DBus.Properties.Get org.kde.KWin.Plugins LoadedPlugins
```

## Configure

Open **System Settings → Window Management → KTileLock** from the Plasma application menu. You can also search for **KTileLock** to go straight to the same page. Use **Apply** to save changes, **Reset** to discard pending edits, or **Defaults** to review the built-in settings before applying them.

If an older installation opens a separate dialog, run `./install-user.sh settings`. Apply or discard any pending edits, close both windows and reopen System Settings from the Plasma menu. This updates only the launchers. You can stay signed in.

| Setting | Default | Effect |
| --- | --- | --- |
| Starting mode | Entire monitor | Used for apps without a profile or remembered choice |
| Switch modes | Meta + F11 | Change the current fullscreen window |
| Remember each window | On | Keep independent choices while multiple windows are open |
| Reuse on reopen | On | Reuse the last manual choice for new windows of the same app |
| Follow KDE tiles | On | Consult the current desktop layout when no usable frame is available |
| Notifications | Off | Show a brief Plasma message on manual switches |

### Give one application a different default

To make a browser start in window-sized fullscreen, select its application ID, choose **Previous window size**, click **Set profile**, then **Apply**. Open a new browser window to check it. To find an unfamiliar ID, toggle the app once with memory enabled and reopen the panel.

Explicit profiles take priority over saved history. The shortcut still works in individual windows. To return to automatic memory, remove the profile and apply the change. **Forget saved choices** clears history while preserving explicit profiles.

### Where does a window go?

KWin's pre-fullscreen frame takes priority. If it is missing, the plugin can use the last usable window frame or a live KDE tile. When moving between outputs, it maps the previous frame to the destination. If no usable frame or tile exists, it picks a horizontal third without prompting.

## Update or recover

| Command | Result |
| --- | --- |
| `./upgrade.sh status` | Compare the staged build's KWin version with the installed runtime |
| `./upgrade.sh` | Rebuild, test and stage an upgrade |
| `./install-user.sh settings` | Refresh the native settings page after a KDE update, keeping the installed binaries and preferences |
| `./install-user.sh previous` | Restore the preceding native build when compatible |
| `./install-user.sh rollback` | Disable the plugin, remove its installed files and restore the prior legacy script setting |

Sign out and back in after changing binaries. If Plasma fails to start, open a text console with **Ctrl + Alt + F3**, sign in as the same user, return to this checkout and run the rollback command. Keep a copy of the checkout on a disk available at login.

## Local data and installation scope

KTileLock keeps the original `tilefullscreen` plugin, settings and launcher identifiers so existing Tile Fullscreen installations retain their preferences, profiles and shortcuts.

- Preferences and optional application history live in `~/.config/tilefullscreenrc`. The plugin stores application IDs and mode choices locally. It does not record window titles, URLs or screen content.
- The installer uses `~/.local/lib/tilefullscreen` for binaries and a compatible backup, and the user data directory for desktop entries. The build cache defaults to `~/.cache/tilefullscreen`.
- To find the native panel, the Plasma menu uses a per-user copy of `systemsettings.desktop` with a Qt plugin path for that launch. The installer keeps KDE's translations, actions and shortcuts. It leaves custom launchers alone. Running `/usr/bin/systemsettings` directly can skip the local plugin path. If the page is missing, close System Settings and start it from the menu.
- It configures the user service `plasma-kwin_wayland.service` with a scoped Qt plugin search path. It enables `tilefullscreen` in `kwinrc` and disables the legacy `fullscreenprevious` script to prevent a shortcut conflict. Rollback preserves preferences.

## Development and license

The plugin uses KWin's pending fullscreen request to adjust geometry before the client commits its size. Ordinary resizing updates the cached frame. See the [developer guide](CONTRIBUTING.md) for tests, documentation and the release process.

Licensed under [GPL-2.0-or-later](LICENSE). The [KWin header notes](vendor/kwin/README.md) identify the matching KDE source and retained upstream notices.
