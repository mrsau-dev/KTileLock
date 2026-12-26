# Ubuntu / Debian, Qt 6 and KWin 6.6. Use SDK=/path/to/extracted/usr for local headers.
SDK ?= /usr
ARCH := $(shell $(CXX) -print-multiarch)
QT := $(SDK)/include/$(ARCH)/qt6
KF := $(SDK)/include/KF6
MOC ?= $(SDK)/lib/qt6/libexec/moc
KWIN := $(SDK)/include/kwin
INCLUDES := $(KWIN) $(QT) $(QT)/QtCore $(QT)/QtGui $(QT)/QtWidgets $(QT)/QtDBus \
            $(QT)/QtQuick $(QT)/QtQml $(KF) $(wildcard $(KF)/*) $(SDK)/include
CPPFLAGS += -Isrc -Ibuild -idirafter vendor/kwin $(addprefix -isystem ,$(INCLUDES))
CXXFLAGS += -std=c++20 -O2 -Wall -Wextra -Wpedantic -fPIC -fvisibility=hidden
PLUGIN := build/kwin/plugins/tilefullscreen.so

.PHONY: all test check-version
all: check-version $(PLUGIN)

# Keep the plugin and the KDE control module on the same public release.
# Reject ambiguous values before interpolating the version into JSON.
check-version:
	@awk 'NR != 1 || !/^(0|[1-9][0-9]*)[.](0|[1-9][0-9]*)[.](0|[1-9][0-9]*)$$/ {exit 1} END {if (NR != 1) exit 1}' VERSION || { echo "Expected one MAJOR.MINOR.PATCH line in VERSION"; exit 1; }
	@grep -Fqx "## $$(cat VERSION)" CHANGELOG.md || { echo "Missing changelog entry"; exit 1; }
	@grep -Fqx "    local release=$$(cat VERSION)" install.sh || { echo "Installer version mismatch"; exit 1; }
	@for script in install.sh uninstall.sh; do \
		grep -Fqx "curl -fsSL https://github.com/mrsau-dev/KTileLock/releases/latest/download/$$script | bash" README.md || \
		{ echo "README command mismatch for $$script"; exit 1; }; \
	done

.PHONY: release-test
release-test: check-version
	bash tests/release.sh

build/%.json: src/%.json.in VERSION | check-version
	mkdir -p build
	sed "s/@VERSION@/$$(cat VERSION)/g" $< > $@

build/plugin.moc: src/plugin.cpp build/metadata.json $(KWIN)/config-kwin.h
	mkdir -p build
	$(MOC) -Ibuild -I$(KWIN) -I$(QT) -I$(QT)/QtCore $< -o $@

$(PLUGIN): src/plugin.cpp src/geometry.h src/draggeometry.h src/dragfilter.h src/lockindicator.h src/preferences.h build/plugin.moc $(wildcard vendor/kwin/*/*.h)
	mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DKTILELOCK_VERSION=\"$$(cat VERSION)\" -shared -Wl,-z,defs,-z,now -o $@ $< \
	  -l:libkwin.so.6 -l:libQt6DBus.so.6 -l:libKF6GlobalAccel.so.6 -l:libQt6Gui.so.6 -l:libQt6Core.so.6
	sed -n 's/^#define KWIN_PLUGIN_VERSION_STRING "\(.*\)"/\1/p' $(KWIN)/config-kwin.h > build/kwin-version

build/geometry-test: tests/geometry.cpp src/geometry.h src/draggeometry.h
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -o $@ $< -l:libQt6Core.so.6

build/preferences-test: tests/preferences.cpp src/preferences.h
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -o $@ $< -l:libQt6Core.so.6

build/indicator-test: tests/indicator.cpp src/lockindicator.h
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -o $@ $< -l:libQt6Gui.so.6 -l:libQt6Core.so.6

test: check-version build/geometry-test build/preferences-test build/indicator-test
	./build/indicator-test
	./build/preferences-test
	./build/geometry-test

build/wayland-test: tests/wayland.cpp src/preferences.h
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -o $@ $< -l:libQt6Gui.so.6 -l:libQt6DBus.so.6 -l:libQt6Core.so.6

.PHONY: integration
integration: $(PLUGIN) build/wayland-test
	./tests/virtual-session.sh
	bash tests/settings-host.sh

KCM := build/plasma/kcms/systemsettings/kcm_tilefullscreen.so
KCM_LIBS := -l:libKF6KCMUtils.so.6 -l:libKF6KCMUtilsCore.so.6 -l:libKF6CoreAddons.so.6 \
            -l:libKF6GlobalAccel.so.6 -l:libQt6Widgets.so.6 -l:libQt6DBus.so.6 \
            -l:libQt6Gui.so.6 -l:libQt6Core.so.6
all: $(KCM)

build/settings.moc: src/settings.cpp build/settings.json
	mkdir -p build
	$(MOC) -Ibuild -I$(KF)/KCoreAddons -I$(QT) -I$(QT)/QtCore $< -o $@

$(KCM): src/settings.cpp src/preferences.h build/settings.moc
	mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -shared -Wl,-z,defs,-z,now -o $@ $< $(KCM_LIBS)

build/settings-test: tests/settings.cpp src/preferences.h
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -o $@ $< $(KCM_LIBS)

integration: $(KCM) build/settings-test

.PHONY: installer-test
installer-test: package
	bash tests/installer.sh

.PHONY: package
package: all
	./packaging/build-deb.sh

.PHONY: native-test
native-test: package build/wayland-test
	bash tests/native-path.sh

# A private KWin fixture, outside the installed plugin tree and never packaged.
build/resizeprobe.moc: tests/resizeprobe.cpp tests/resizeprobe.json
	mkdir -p build
	$(MOC) -Ibuild -I$(KWIN) -I$(QT) -I$(QT)/QtCore $< -o $@

build/fixture/kwin/plugins/resizeprobe.so: tests/resizeprobe.cpp build/resizeprobe.moc
	mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -shared -Wl,-z,defs,-z,now -o $@ $< \
	  -l:libkwin.so.6 -l:libQt6Core.so.6 -l:libQt6Gui.so.6

.PHONY: resize-test
resize-test: all build/wayland-test build/fixture/kwin/plugins/resizeprobe.so
	bash tests/resize-session.sh
	bash tests/resize-session.sh qt disabled
	bash tests/resize-session.sh qt move-disabled
	bash tests/resize-session.sh qt standard cross
