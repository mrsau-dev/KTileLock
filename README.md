# KTileLock

Watch a fullscreen video in one part of your screen while you work in another. KTileLock keeps the video inside the window you arranged. Press **Meta + F11** to switch between that window and the entire monitor.

[Install](#install) · [First use](#first-use) · [Settings](#settings) · [Uninstall](#uninstall) · [Troubleshooting](#troubleshooting) · [Version](VERSION) · [Changes](CHANGELOG.md)

## Install

**For Kubuntu with KDE Plasma 6 on Wayland.** Tested on Kubuntu 26.04 with KWin 6.6.7. To check your session, open **System Settings → About this System** and look for **Graphics Platform**. If it says **X11**, sign out and choose **Plasma (Wayland)** at the login screen first.

1. Open **Konsole** from the application menu.
2. Copy the whole line below, paste it with **Ctrl + Shift + V**, then press **Enter**. Run it as your normal user. You don't need to download the project or install Git first.

```bash
curl -fsSL https://raw.githubusercontent.com/mrsau-dev/KTileLock/v0.0.3/install.sh | bash
```

3. If the installer lists missing tools, type **y** and press **Enter** to let Ubuntu install them. You may need to enter your password and confirm APT's package list. The terminal hides your password as you type. Answer **n** to stop.
4. Wait for **KTileLock 0.0.3 installed**. Building and testing may take a few minutes. The installer runs fullscreen and settings tests before making changes to KDE. If you see an error instead, see [Troubleshooting](#troubleshooting).
5. Save your work, **sign out of Plasma and sign back in**. This lets KDE load the plugin. Closing Konsole alone won't activate it.

The command runs [this installer](install.sh) from the [v0.0.3 release](https://github.com/mrsau-dev/KTileLock/tree/v0.0.3). Only run it if you trust the source. It downloads the tagged code, checks your desktop, builds the plugin and tests it on a temporary desktop. Only missing system tools require administrator access. It never signs you out.

## First use

1. Move your browser to one side of your screen. Resize it normally, or hold **Shift** as you drag it into a KDE tile.
2. Click a video's fullscreen button. For the whole browser, use **F11** instead.
3. While fullscreen, press **Meta + F11**. **Meta** is usually the key with the Windows logo. The video should now fill only the space your browser occupied.
4. Press **Meta + F11** again for the entire monitor. Use the player's exit button or the browser's **F11** to leave fullscreen.

A padlock appears in the center of the window when fullscreen locks, including when KTileLock remembers a previous choice. It stays for 800 ms and fades over 200 ms. You can keep clicking and typing.

The shortcut only works while the app is fullscreen. KTileLock remembers the mode you chose. To watch two videos side by side, use two separate browser windows and repeat these steps in each. Some websites pause playback when you switch windows.

## Settings

Open **System Settings → Window Management → KTileLock** from the Plasma application menu. You can also search for **KTileLock**. Click **Apply** to save. If a video is already fullscreen, exit fullscreen and enter it again to try a new starting mode.

| Setting | Default | What it does |
| --- | --- | --- |
| Default fullscreen mode | Entire monitor | Choose **Previous window size** to keep fullscreen inside the window by default. |
| Switch modes | Meta + F11 | Choose a different shortcut if this one is already in use. |
| Remember the last mode in each window | On | Two open windows can remember different modes. |
| Reuse the last choice when reopening an app | On | New windows can inherit the last choice for that app. Requires window memory. |
| Use the KDE tile under the pointer | On | If the previous frame is missing, try the KDE tile layout. Without a usable tile or frame, use a third of the screen. |
| Briefly show a padlock | On | Show a lock inside the window when confined fullscreen starts. |
| Show a notification | Off | Show a brief message when you switch modes. |

**Example:** To keep Brave inside its window, choose `brave-browser` under **Application profiles**, select **Previous window size**, click **Set profile**, then **Apply**. Open a new Brave window to try it. This affects all sites in Brave. You can still switch modes in individual windows.

An app profile takes priority over remembered choices and the default. **Remove** deletes a selected profile when you apply. **Forget saved choices** clears the history and keeps explicit profiles. **Reset** discards pending edits. **Defaults** prepares the original settings, including an empty profile list, for you to review before applying.

## Update

Upgrading from an earlier version? Run the [install command](#install) once. Your preferences, profiles and shortcut carry over. No need to uninstall first. If setup fails while applying the update, the installer tries to restore the previous setup.

KWin is the part of KDE that manages your windows. KTileLock runs inside it, so the plugin must match your KWin version. After a KWin update, rerun the install command for a compatible release and sign out and back in. The command above always installs **0.0.3**. For a newer KTileLock release, use the command in the [latest README](https://github.com/mrsau-dev/KTileLock#install).

KTileLock now adds its own folder to KWin’s plugin search path at each login. Other plugins such as KWorkspaceRecall keep their own folders. After updating from 0.0.2, sign out and back in once for the change to take effect.

## Uninstall

Open Konsole and paste this command. It works offline after installing version 0.0.3.

```bash
~/.local/lib/ktilelock/uninstall.sh
```

Sign out and back in to finish. This removes the plugin, its backup and its managed settings entries. It restores the previous legacy script setting where recorded. It keeps your preferences, downloaded build files and Ubuntu packages.

## Troubleshooting

| What you see | What to do |
| --- | --- |
| `curl: command not found` | Run `sudo apt install curl`, then retry the install command. |
| The Plasma Wayland service is inactive | Sign in to Plasma (Wayland) and run the command inside Konsole on that desktop. |
| KWin files are unavailable | Run `sudo apt update` and retry. If the exact version of `kwin-dev` is unavailable, wait for matching Kubuntu packages. |
| Unsupported KWin version or mismatched files | Use a release compatible with your KWin version. Do not bypass the version check. |
| Custom launcher or KWin service file detected | The installer stops to protect your custom KDE setup. See the [developer notes](CONTRIBUTING.md#installation-details). |
| KDE could not refresh the application menu | Sign out and back in. If the menu still looks wrong, run `kbuildsycoca6` in Konsole. KDE checks every launcher, so that command can also report problems with unrelated apps. |
| Settings page missing | Close System Settings completely, then open it from the Plasma application menu. Starting `/usr/bin/systemsettings` directly can skip local plugins. |
| Desktop won't start | Press **Ctrl + Alt + F3**, log in as the same user, run the [uninstall command](#uninstall) and restart the computer. |

Games, XWayland apps and players that create a separate fullscreen window may behave differently. Theater mode on a website may never ask KDE for fullscreen. KTileLock doesn't reopen apps or restore your desktop after a restart.

[Report a problem](https://github.com/mrsau-dev/KTileLock/issues) · [Build and test](CONTRIBUTING.md) · [GPL-2.0-or-later](LICENSE) · [KWin header credits](vendor/kwin/README.md)
