# Contributing to KTileLock

## Build locally

The reference build uses Kubuntu with KWin 6.6.7, C++20, Qt 6 and KDE Frameworks 6. Use headers matching the installed KWin runtime. A typical development environment includes GNU Make, g++, kwin-dev, qt6-base-dev-tools, libkf6globalaccel-dev and libkf6kcmutils-dev with their dependencies.

```bash
make -j2
make test
make release-test
make integration
make resize-test
make package
make installer-test
make native-test
```

To use development packages extracted into a private SDK, export `SDK=/absolute/path/to/extracted/usr` before running Make. The default is `/usr`. The build links to the system's Debian multiarch runtime libraries. Three [upstream headers](vendor/kwin/README.md) are available as a fallback for missing tile declarations.

The build and tests use `build/` and temporary desktops. They do not install anything. Packaging requires `dpkg-dev` and `desktop-file-utils`. Use `./install-user.sh install` to install a tested local package or `./upgrade.sh` to build, test and install in one step.

## Installation details

The package stages both binaries in `/usr/lib/<Debian multiarch triplet>/qt6/plugins/` under `kwin/plugins/` and `plasma/kcms/systemsettings/`. A separate application entry launches `systemsettings kcm_tilefullscreen`. No environment variables, service drop-ins or system launcher overrides are installed. The package is built without root privileges. Standard Debian tools generate library dependencies and package metadata. There are no privileged maintainer scripts.

The plugin stays disabled by default. Run `ktilelock enable` as the desktop user for per-account activation. Stable identifiers keep the original shortcut and `~/.config/tilefullscreenrc`. When retiring a previous installation, the command compares launcher records, checks known service-file hashes, and archives only managed files under the user's state directory. If migration fails, it restores those files and plugin switches. A successful APT install remains installed. The launcher and service files of unrelated plugins are never rewritten.

Use `ktilelock status` to compare the package version, enabled setting and running build. The plugin exposes its compiled version through the read-only `org.kde.KTileLock.version` method at `/KTileLock` on KWin’s session bus. For older builds the command checks KWin’s loaded plugin list. An unavailable bus is reported separately.

`ktilelock disable` disables one account. `ktilelock uninstall` checks the invoking account’s saved switches before asking APT to remove the package for the entire computer. Preferences are retained.

Use `KTILELOCK_TEST_NATIVE=1 make integration` after installation to test discovery with ordinary KDE paths in an isolated session. Development tests set a temporary search path for uninstalled builds only.

## What to test

- **Stable downloads** — `make release-test` checks the version, stable links, piped commands and GitHub release guard without KDE or a network connection. It uses Bash, dpkg, GNU Make and the `script` utility. Run the desktop tests separately before tagging.
- **Installer** — run `make installer-test` as a desktop user. A temporary home and fake service, download and sudo commands isolate failure checks, APT consent, upgrades, rollback and removal. The prompt checks require the `script` utility from util-linux.
- **Native discovery** — The optional `make native-test` probe extracts the package into a temporary Qt installation and starts private KWin with 5,000 unrelated directories on its search path. These are directories, not 5,000 running plugins.
- **Geometry** — offset and negative coordinates, custom tile boundaries, invalid frames, monitor changes and fallback thirds.
- **Move and resize** — `make resize-test` uses a private virtual KWin process with a test-only input plugin. It checks ordinary clicks, edge and corner drags, Meta and Alt movement, cursor feedback, cancellation, restored geometry and both opt-outs. The three-monitor test first gives a second app focus and moves the original locked window with both mouse buttons before any resize. It also cancels a move across a monitor boundary and reopens fullscreen with the window spanning two screens. The fixture is excluded from the package.
- **Shift to snap** — The three-monitor test releases Meta before pressing Shift. It checks KWin’s outline on two monitors, releases Shift without moving the pointer, cancels with Esc, then drops into a tile and checks the geometry after exiting and re-entering fullscreen.
- **Browsers** — Run `bash tests/resize-session.sh google-chrome f11 cross` for three monitors or omit `cross` for one. Replace `f11` with `video` to exercise a local video element. Substitute `brave-browser` to test Brave. Each run uses a temporary profile and a local page.
- **Preferences** — default modes, application identity, persistence opt-outs, profile precedence and clearing history.
- **Integration** — a private D-Bus session, temporary home and virtual KWin display. The test client checks both padlocks before fullscreen, ordinary resizing, repeated entries, six widths, intermediate resizes, a second process and the settings module. The test requires Qt Wayland, qdbus6, kwin_wayland and dbus-run-session.
- **Settings host** — a second private session launches KDE System Settings using `kstart`, then opens KTileLock and checks that the same process loaded the module. It checks that the distribution launcher hosts the module in the existing process. This requires System Settings, kbuildsycoca6, desktop-file-validate and access to the test process’s Linux memory map.
- **Manual checks** — move a video between uneven tiles, close it and reopen it. Verify ordinary maximize, both fullscreen modes and shortcut changes. For monitor changes, record whether the test used physical or virtual displays.

When reporting a problem, include the plugin version, KWin version, session type, client, scaling, tile arrangement, expected placement and observed result. Remove sensitive window titles and file paths.

## Code and documentation

Document inputs, outputs, side effects and failure behavior for each new function. Explain why timing-sensitive callbacks exist. Keep compositor callbacks short and guard against recursive changes. Add a regression test for behavior changes.

Run `doxygen Doxyfile` and open `build/docs/html/index.html`. Documentation warnings fail generation. Keep generated files, local settings, SDK files and test logs outside Git.

## Versioning

[VERSION](VERSION) is the single source of the public project version. KWin's separate build stamp records binary compatibility. The build generates both Qt metadata files from templates.

For a release, choose an unused three-part version. Increment the patch for fixes and the minor for features. During initial development, document incompatible changes explicitly in the changelog.

1. Update `VERSION` and move the relevant changes from **Unreleased** to a matching heading in [CHANGELOG.md](CHANGELOG.md).
2. Match the source version in `install.sh` to `VERSION`. Keep the two permanent README links unchanged. The versioned example can keep pointing at an older tag. Run `make release-test`, then build and test a clean checkout. Verify both generated metadata files have the same release number.
3. Run `doxygen Doxyfile`, `git diff --check`, and review the files that will be published.
4. Commit the release and create an annotated tag named `v` followed by the exact version. Check for a clean working tree before publishing.
5. Push the commit and tag. The [release workflow](.github/workflows/release.yml) runs for numeric `vMAJOR.MINOR.PATCH` tags. It checks the scripts, rejects mismatched or older versions and publishes the matching changelog section with `install.sh` and `uninstall.sh` as release assets. Mark any manually published preview as a prerelease.
6. Check that GitHub marks the new release **Latest**. The final workflow step advances the `stable` branch to that commit. Download both scripts from the permanent links and compare them with the tagged files before announcing the release. If a job fails, inspect the Actions log and any draft release before retrying.

The README download commands use `stable` so they work even when release attachments are unavailable. If Actions is unavailable, publish the tested tag as a stable GitHub release, confirm **Latest** points to it, then run `git push origin "v$(cat VERSION)^{commit}:refs/heads/stable"` from the tested checkout. Verify that the remote branch points to the same commit as the tag. Never force-push this branch or advance it to a preview.

If a tag push did not start a run, first confirm the tag points to the tested commit and no release or draft exists for it. Open **Actions → Publish stable installers → Run workflow** on `main` and enter the existing tag. The job checks out that tag and uses its scripts and changelog, even if `main` has advanced.

Tag tested releases only. Routine documentation, CI and development commits do not need tags. Do not move an already published tag. Ship corrections to released code under a new number.
