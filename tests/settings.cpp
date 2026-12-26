// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Exercise the installed-style KCM in the private test session.
 */
#include "preferences.h"
#include <KCModule>
#include <KPluginFactory>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QPushButton>
#include <QTreeWidget>
#include <cassert>

/**
 * @brief Check profile creation, Apply, Reset, removal and pending defaults.
 * @param[in,out] argc Argument count consumed by Qt.
 * @param[in,out] argv Command-line options for the test application.
 * @return Zero after saving a confined profile for the next Wayland probe.
 *         Refuses to edit preferences outside the private test session.
 */
int main(int argc, char **argv)
{
    using TileFullscreen::Preferences;
    QApplication app(argc, argv);
    if (qEnvironmentVariable("WAYLAND_DISPLAY") != "tile-test"
        || Preferences::path() != QDir::homePath() + "/config/tilefullscreenrc") {
        return 2;
    }
    QWidget host;
    const auto meta = KPluginMetaData::findPluginById("plasma/kcms/systemsettings", "kcm_tilefullscreen");
    auto *panel = KPluginFactory::instantiatePlugin<KCModule>(meta, &host).plugin;
    assert(panel);
    panel->load();
    auto *root = panel->widget();
    auto *id = root->findChild<QComboBox *>("profileId");
    auto *mode = root->findChild<QComboBox *>("profileMode");
    auto *list = root->findChild<QTreeWidget *>();
    auto *set = root->findChild<QPushButton *>("setProfile");
    auto *remove = root->findChild<QPushButton *>("removeProfile");
    assert(id && mode && list && set && remove);
    auto *move = root->findChild<QCheckBox *>("moveLocked");
    assert(move && move->isChecked());
    move->click();
    auto *resize = root->findChild<QCheckBox *>("resizeLocked");
    assert(resize && resize->isChecked());
    resize->click();
    auto *lock = root->findChild<QCheckBox *>("showLock");
    assert(lock && lock->isChecked());
    lock->click();
    id->setCurrentText("org.example.tileprobe");
    mode->setCurrentIndex(1);
    set->click();
    assert(panel->needsSave() && list->topLevelItemCount() == 1);
    panel->save();
    assert(!Preferences::load().showLock);
    assert(!Preferences::load().moveLocked);
    assert(!Preferences::load().resizeLocked);
    assert(Preferences::load().profiles.value("org.example.tileprobe"));
    list->setCurrentItem(list->topLevelItem(0));
    remove->click();
    assert(!list->topLevelItemCount());
    panel->load();
    assert(list->topLevelItemCount() == 1 && !panel->needsSave());
    panel->defaults();
    assert(lock->isChecked() && !Preferences::load().showLock);
    assert(move->isChecked() && !Preferences::load().moveLocked);
    assert(resize->isChecked() && !Preferences::load().resizeLocked);
    assert(!list->topLevelItemCount() && panel->needsSave());
    assert(Preferences::load().profiles.size() == 1);
    qInfo("PASS: settings module, profile editing, Apply, Reset and Defaults");
}
