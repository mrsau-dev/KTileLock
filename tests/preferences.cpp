// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Verify preference precedence using a temporary configuration directory.
 */
#include "preferences.h"
#include <QTemporaryDir>
#include <cassert>

/**
 * @brief Simulate window and session restarts without touching user preferences.
 * @return Zero when persistence and opt-outs work. An assertion aborts on failure.
 */
int main()
{
    using TileFullscreen::Preferences;
    QTemporaryDir dir;
    assert(dir.isValid());
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    assert(Preferences::path().startsWith(dir.path() + "/"));
    auto prefs = Preferences::load();
    const auto id = Preferences::key("/apps/Brave-Browser.desktop");
    assert(id == "brave-browser");
    assert(!prefs.initial(id));
    prefs.record(id, true);
    prefs.record("", true);
    prefs = Preferences::load();
    assert(prefs.initial(id) && !prefs.initial("other") && !prefs.initial(""));
    prefs.persist = false;
    prefs.record(id, false);
    assert(!prefs.initial(id) && Preferences::load().initial(id));
    prefs.persist = true;
    prefs.remember = false;
    assert(!prefs.initial(id));
    prefs.remember = true;
    assert(prefs.showLock);
    assert(prefs.moveLocked);
    prefs.moveLocked = false;
    assert(prefs.resizeLocked);
    prefs.resizeLocked = false;
    prefs.showLock = false;
    assert(!prefs.notify);
    prefs.notify = true;
    prefs.profiles.insert(id, false);
    prefs.profiles.insert("org.kde.haruna", true);
    assert(prefs.save());
    auto restored = Preferences::load();
    assert(restored.notify && !restored.showLock);
    assert(!restored.moveLocked);
    assert(!restored.resizeLocked);
    assert(!restored.initial(id) && restored.initial("org.kde.haruna"));
    restored.record(id, false);
    assert(Preferences::load().saved.value(id));
    assert(restored.save(true));
    assert(Preferences::load().saved.isEmpty());
}
