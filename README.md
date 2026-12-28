# KTileLock

Watch a fullscreen video in one part of your screen while you work in another. KTileLock keeps the video inside the window you arranged. Press **Meta + F11** to switch between that window and the entire monitor.

[Install](#install) · [First use](#first-use) · [Settings](#settings) · [Uninstall](#uninstall) · [Troubleshooting](#troubleshooting) · [Version](VERSION) · [Changes](CHANGELOG.md)

## Install

**For Kubuntu with KDE Plasma 6 on Wayland.** Tested on Kubuntu 26.04 with KWin 6.6.7. To check your session, open **System Settings → About this System** and look for **Graphics Platform**. If it says **X11**, sign out and choose **Plasma (Wayland)** at the login screen first.

1. Open **Konsole** from the application menu.
2. Copy the whole line below, paste it with **Ctrl + Shift + V**, then press **Enter**. Run it as your normal user. You don't need to download the project or install Git first.

```bash
curl -fsSL https://raw.githubusercontent.com/mrsau-dev/KTileLock/stable/install.sh | bash
```

3. If the installer lists missing tools, type **y** and press **Enter** to let Ubuntu install them. After building and testing, it uses APT to install the local `ktilelock` package on this computer. Review the package list. Type your password in Konsole if Ubuntu asks. The terminal hides it as you type.
4. Wait for **Enabled for your account**. Building and testing may take a few minutes. The installer runs fullscreen and settings tests before making changes to KDE. If you see an error instead, see [Troubleshooting](#troubleshooting).
5. Save your work, **sign out of Plasma and sign back in**. This lets KDE load the plugin. Closing Konsole alone won't activate it.

The command downloads and runs [install.sh](https://github.com/mrsau-dev/KTileLock/blob/stable/install.sh) from the `stable` branch. This branch points to the [latest stable release](https://github.com/mrsau-dev/KTileLock/releases/latest). Review the script first and run it only if you trust the source. It builds the matching tagged code and tests it on a temporary desktop. Installing the package requires administrator access. The installer enables KTileLock for your account and never signs you out. Other users can opt in with `ktilelock enable`.

**Already have a local .deb?** Open Konsole in its folder. For an amd64 build of this version, run the following command.

```bash
sudo apt install ./ktilelock_0.4.2_amd64.deb && ktilelock enable
```

Use a package built for your KWin version. If you installed through Discover, run `ktilelock enable` as your normal desktop user to finish migration.

## First use

1. Move your browser to one side of your screen. Resize it normally, or hold **Shift** as you drag it into a KDE tile.
2. Press **Meta + F11** while the window is active. **Meta** is usually the key with the Windows logo. A **closed padlock** means fullscreen will stay in that window. An **open padlock** means fullscreen will use the entire monitor. Press again to switch.
3. Move or resize the window as usual. Click a video's fullscreen button or press **F11** for the whole browser. A locked window uses its latest size and position.
4. Press **Meta + F11** during fullscreen to switch modes immediately. Use the player's exit button or the browser's **F11** to leave fullscreen.

A padlock appears in the center of the window when you switch modes and when you enter locked fullscreen. It stays for 800 ms and fades over 200 ms. You can keep clicking and typing.

By default, the choice stays with that window across fullscreen sessions. If you turn off window memory, the choice resets when you leave fullscreen. To watch two videos side by side, use two separate browser windows and repeat these steps in each. Some websites pause playback when you switch windows.

## Move while fullscreen

Point anywhere inside a locked fullscreen window. Hold **Meta**, press and hold the **right mouse button**, then drag. KDE’s usual **Meta + left-drag** also works. You can leave another window focused while you move the video. A closed hand appears. Release the mouse button to keep the new position, or press **Esc** while dragging to return to where you started.

You can move between monitors or leave the window across two screens. It keeps its size, so part of it may extend beyond a smaller monitor. Grab any visible part to move it again, or left-drag a visible edge without Meta to resize it. Ordinary right-clicks and playback controls still work as usual.

KDE’s left-button move gesture also works. The default is **Meta + left-drag**. If you use **Alt** for KDE window actions, use **Alt + left-drag** instead. The right-button gesture always uses **Meta**.

## Snap to a KDE tile while fullscreen

1. Start dragging a locked fullscreen window with **Meta + right-drag** or KDE’s left-button move gesture.
2. Keep the mouse button down. Release **Meta**, then hold **Shift**. Move the pointer over the tile you want, even on another monitor.
3. When KDE outlines the tile, release the mouse button first. The window fits the highlighted area and stays fullscreen.

Release **Shift** first to keep moving freely, or press **Esc** to cancel the drag. Use **Meta + T** to edit your KDE layout. KTileLock copies the tile’s size and position when you drop the window. You can still move it independently afterward.

## Resize while fullscreen

1. Focus the window and enter locked fullscreen. If it fills the monitor, press **Meta + F11**.
2. Move the pointer just inside an edge or corner until the resize cursor appears.
3. Hold the left mouse button and drag. Release to keep the new size, or press **Esc** during the drag to undo it.

The opposite edge stays in place. The window keeps its new frame when you leave fullscreen and enter it again. The drag affects only this window. Your KDE tile layout and neighboring windows stay as they were.

The grip uses the outer five logical pixels of the active window. If it overlaps an app's controls, you can disable it in Settings. Normal windows and entire-monitor fullscreen keep their usual mouse behavior.

## Settings

Open **System Settings → Window Management → KTileLock** from the Plasma application menu. You can also search for **KTileLock**. Click **Apply** to save. If a video is already fullscreen, exit fullscreen and enter it again to try a new starting mode.

| Setting | Default | What it does |
| --- | --- | --- |
| Default fullscreen mode | Entire monitor | Choose **Previous window size** to keep fullscreen inside the window by default. |
| Lock or unlock fullscreen | Meta + F11 | Switch the active window's mode before or during fullscreen. |
| Remember the last mode in each window | On | Two open windows can remember different modes. |
| Reuse the last choice when reopening an app | On | New windows can inherit the last choice for that app. Requires window memory. |
| Use the KDE tile under the pointer | On | If the previous frame is missing, try the KDE tile layout. Without a usable tile or frame, use a third of the screen. |
| Move locked fullscreen windows | On | Use Meta + right-drag or KDE’s left-button move gesture, including across monitors. |
| Drag edges and corners | On | Resize the active window during locked fullscreen. |
| Briefly show a padlock | On | Confirm locking and unlocking in the window and show a lock on confined fullscreen entry. |
| Show a notification | Off | Show a brief message when you switch modes. |

**Example:** To keep Brave inside its window, choose `brave-browser` under **Application profiles**, select **Previous window size**, click **Set profile**, then **Apply**. Open a new Brave window to try it. This affects all sites in Brave. You can still switch modes in individual windows.

An app profile takes priority over remembered choices and the default. **Remove** deletes a selected profile when you apply. **Forget saved choices** clears the history and keeps explicit profiles. **Reset** discards pending edits. **Defaults** prepares the original settings, including an empty profile list, for you to review before applying.

## Update

Run the same [install command](#install) whenever you want to update. It checks the installed package and upgrades to the latest stable release, keeping your preferences, profiles and shortcut. Updates run only when you start them. Running it again on the same version rebuilds the plugin for the current KWin. If your package is newer, the installer stops.

**Need a specific version?** For example, this command stays on v0.4.1 even after newer versions come out. Replace `v0.4.1` with a [published tag](https://github.com/mrsau-dev/KTileLock/tags) that includes an installer. Older installers follow their own upgrade rules.

```bash
curl -fsSL https://raw.githubusercontent.com/mrsau-dev/KTileLock/v0.4.1/install.sh | bash
```

When migrating from an older per-user install, KTileLock backs up the managed files under `~/.local/state/ktilelock/`. It retires its old KWin startup override and local System Settings launcher after the package is installed. Custom edits stop migration for review.

KDE discovers both modules in its standard Qt 6 plugin directories. KTileLock no longer sets `QT_PLUGIN_PATH`, edits the KWin user service or replaces the System Settings launcher. Other plugin paths can change independently.

To check an upgrade, run this command inside your Plasma session.

```bash
ktilelock status
```

Compare the installed version with **Running in KWin**. If both match and the plugin is enabled, the update is active. If KWin is running an older version or cannot report one yet, save your work, sign out and sign back in. Locking the screen keeps the same session running.

If the installed version itself is still old, check that the installer finished and that you approved the package installation. If the command reports a KWin compatibility error after a system update, rebuild with the install command above.

## Uninstall

To disable KTileLock only for your account, run `ktilelock disable` and sign out and back in. To remove the package **for all users**, run this command in Konsole.

```bash
ktilelock uninstall
```

The command above works offline. You can also use the permanent download link. It runs the same uninstaller from the package on your computer.

```bash
curl -fsSL https://raw.githubusercontent.com/mrsau-dev/KTileLock/stable/uninstall.sh | bash
```

Review APT’s removal list before confirming. Sign out and back in to finish. Preferences, migration backups and downloaded build files are kept. The command restores the previous script switch for your account when the original script still exists.

## Troubleshooting

| What you see | What to do |
| --- | --- |
| `curl: command not found` | Run `sudo apt install curl`, then retry the install command. |
| The Plasma Wayland service is inactive | Sign in to Plasma (Wayland) and run the command inside Konsole on that desktop. |
| KWin files are unavailable | Run `sudo apt update` and retry. If the exact version of `kwin-dev` is unavailable, wait for matching Kubuntu packages. |
| Unsupported KWin version or mismatched files | Use a release compatible with your KWin version. Do not bypass the version check. |
| Custom launcher or KWin service file detected | The installer stops to protect your custom KDE setup. See the [developer notes](CONTRIBUTING.md#installation-details). |
| KDE could not refresh the application menu | Sign out and back in. If the menu still looks wrong, run `kbuildsycoca6` in Konsole. KDE checks every launcher, so that command can also report problems with unrelated apps. |
| Settings page missing | Close System Settings completely, then open it from the Plasma application menu. Run `ktilelock status` to check the installed package and KWin version. |
| Desktop won't start | Press **Ctrl + Alt + F3**, log in as the same user, run `ktilelock disable` and restart the computer. |

Games, XWayland apps and players that create a separate fullscreen window may behave differently. Theater mode on a website may never ask KDE for fullscreen. KTileLock doesn't reopen apps or restore your desktop after a restart.

[Report a problem](https://github.com/mrsau-dev/KTileLock/issues) · [Build and test](CONTRIBUTING.md) · [GPL-2.0-or-later](LICENSE) · [KWin header credits](vendor/kwin/README.md)
