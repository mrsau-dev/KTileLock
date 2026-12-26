# Contributing to KTileLock

## Build locally

The reference build uses Kubuntu with KWin 6.6.7, C++20, Qt 6 and KDE Frameworks 6. Use headers matching the installed KWin runtime. A typical development environment includes GNU Make, g++, kwin-dev, qt6-base-dev-tools, libkf6globalaccel-dev and libkf6kcmutils-dev with their dependencies.

```bash
make -j2
make test
make integration
make installer-test
```

To use development packages extracted into a private SDK, export `SDK=/absolute/path/to/extracted/usr` before running Make. The default is `/usr`. The build links to the system's Debian multiarch runtime libraries. Three [upstream headers](vendor/kwin/README.md) are available as a fallback for missing tile declarations.

The build places the plugin and settings module in `build/`. Running the commands above does not install them. Use `./install-user.sh install` only to stage a build for the next login. Review the [recovery steps](README.md#troubleshooting) first.

## Installation details

`install.sh` downloads the tagged GitHub archive into a temporary directory. To build and install a local checkout instead, use `./upgrade.sh`. Both paths require the active Plasma Wayland user service. The build uses `~/.cache/ktilelock` by default. The installed files in `~/.local/lib/ktilelock` include an offline copy of the uninstaller. The legacy identifiers preserve `~/.config/tilefullscreenrc` and the shortcut. History stores application IDs and modes, never URLs, window titles or screen contents.

KWin reads `desktop/kwin.conf` as a user service drop-in. At startup, `desktop/plugin-path.sh` appends the KTileLock root once to the service’s inherited `QT_PLUGIN_PATH`. The helper writes a single quoted assignment to an optional, private runtime file. Systemd rereads it for the next command. The service removes that file after startup and before the next attempt. The helper is optional so a missing plugin cannot prevent login. System Settings launchers call the same helper with `settings`, preserving their own inherited paths and arguments.

Do not set a global plugin path. Other plugins can use their own startup hooks with unique runtime files. Keep each hook and its EnvironmentFile in the same drop-in so they compose in order. A later, static EnvironmentFile assigning the same variable can still override earlier files. The installer refuses modified launchers or service files.

The installer saves the files it may replace in a private temporary directory. It restores those files on setup errors. It only changes KWin’s plugin switches on a first installation. An abrupt power loss or a forced kill can prevent recovery. The installer validates its launchers before asking KDE to refresh the application menu. Run `kbuildsycoca6` separately for the full desktop diagnostics, or `make integration` for individual test results.

From a checkout, `./upgrade.sh status` checks the installed binaries, uninstaller and KWin build stamp. `./install-user.sh settings` refreshes the menu registration. `./install-user.sh previous` restores a compatible backup. `./uninstall.sh` and `./install-user.sh rollback` remove the installation. Sign out and back in after changing binaries.

## What to test

- **Installer** — run `make installer-test` as a desktop user. A temporary home and fake service, download and sudo commands isolate failure checks, APT consent, upgrades, rollback and removal. The prompt checks require the `script` utility from util-linux.
- **Geometry** — offset and negative coordinates, custom tile boundaries, invalid frames, monitor changes and fallback thirds.
- **Preferences** — default modes, application identity, persistence opt-outs, profile precedence and clearing history.
- **Integration** — a private D-Bus session, temporary home and virtual KWin display. The test client exercises six widths, inspects intermediate resizes, starts a second process, and checks the settings module. The test requires Qt Wayland, qdbus6, kwin_wayland and dbus-run-session.
- **Settings host** — a second private session launches KDE System Settings using `kstart`, then opens KTileLock and checks that the same process loaded the module. It tests migration, repeated registration, removal and protection of custom launchers. This requires System Settings, kbuildsycoca6, desktop-file-validate and access to the test process’s Linux memory map.
- **Manual checks** — move a video between uneven tiles, close it and reopen it. Verify ordinary maximize, both fullscreen modes and shortcut changes. For monitor changes, record whether the test used physical or virtual displays.

When reporting a problem, include the plugin version, KWin version, session type, client, scaling, tile arrangement, expected placement and observed result. Remove sensitive window titles and file paths.

## Code and documentation

Document inputs, outputs, side effects and failure behavior for each new function. Explain why timing-sensitive callbacks exist. Keep compositor callbacks short and guard against recursive changes. Add a regression test for behavior changes.

Run `doxygen Doxyfile` and open `build/docs/html/index.html`. Documentation warnings fail generation. Keep generated files, local settings, SDK files and test logs outside Git.

## Versioning

[VERSION](VERSION) is the single source of the public project version. KWin's separate build stamp records binary compatibility. The build generates both Qt metadata files from templates.

For a release, choose an unused three-part version. Increment the patch for fixes and the minor for features. During initial development, document incompatible changes explicitly in the changelog.

1. Update `VERSION` and move the relevant changes from **Unreleased** to a matching heading in [CHANGELOG.md](CHANGELOG.md).
2. Match the release in `install.sh` and the README download URLs to `VERSION`. Run `make check-version`, then build and test a clean checkout. Verify both generated metadata files have the same release number.
3. Run `doxygen Doxyfile`, `git diff --check`, and review the files that will be published.
4. Commit the release and create an annotated tag named `v` followed by the exact version. Check for a clean working tree before publishing.

Do not move an already published tag. Ship corrections under a new number.
