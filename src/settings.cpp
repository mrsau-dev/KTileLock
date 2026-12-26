// SPDX-License-Identifier: GPL-2.0-or-later
/** @file
 *  @brief Native KDE control module for the KTileLock plugin.
 */
#include "preferences.h"
#include <KCModule>
#include <KGlobalAccel>
#include <KPluginFactory>
#include <QCheckBox>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>

using TileFullscreen::Preferences;

/// Edits a working copy. Apply writes once and asks KWin to reload its policy.
class FullscreenSettings final : public KCModule
{
    Q_OBJECT
public:
    /**
     * @brief Build the mode, shortcut and application controls.
     * @param[in] parent Host widget provided by KDE.
     * @param[in] data Metadata for this installed module.
     * @post The controls are connected. The host calls load() to populate them.
     */
    FullscreenSettings(QObject *parent, const KPluginMetaData &data)
        : KCModule(qobject_cast<QWidget *>(parent), data)
    {
        setButtons(Apply | Default);
        auto *page = new QVBoxLayout(widget());
        auto *form = new QFormLayout;
        page->addLayout(form);
        m_mode = modeBox();
        form->addRow(tr("Default fullscreen mode"), m_mode);
        m_shortcut = new QKeySequenceEdit;
        m_shortcut->setMaximumSequenceLength(1);
        form->addRow(tr("Lock or unlock fullscreen"), m_shortcut);
        m_shortcut->setToolTip(tr("Use this shortcut before or during fullscreen to switch modes for the active window."));
        connect(m_shortcut, &QKeySequenceEdit::keySequenceChanged, this, &KCModule::markAsChanged);
        m_remember = option(form, tr("Remember the last mode in each window"));
        m_persist = option(form, tr("Reuse the last choice when reopening an app"));
        connect(m_remember, &QCheckBox::toggled, m_persist, &QWidget::setEnabled);
        m_tiles = option(form, tr("Use the KDE tile under the pointer if the old size is missing"));
        m_move = option(form, tr("Move locked fullscreen windows with Meta + right-drag or KDE’s move gesture"));
        m_move->setObjectName("moveLocked");
        m_move->setToolTip(tr("Drag with Meta and the right mouse button or KDE’s left-button move gesture. Hold Shift during the drag to fit a KDE tile."));
        m_resize = option(form, tr("Drag edges and corners to resize locked fullscreen windows"));
        m_resize->setObjectName("resizeLocked");
        m_lock = option(form, tr("Briefly show a padlock when locking or unlocking fullscreen"));
        m_lock->setObjectName("showLock");
        m_notify = option(form, tr("Show a notification when switching modes"));

        auto *group = new QGroupBox(tr("Application profiles"));
        page->addWidget(group, 1);
        auto *layout = new QVBoxLayout(group);
        auto *hint = new QLabel(tr("Profiles set the starting mode for each new window. "
                                   "The shortcut can still switch modes in that window."));
        hint->setWordWrap(true);
        layout->addWidget(hint);
        m_list = new QTreeWidget;
        m_list->setHeaderLabels({tr("Application ID"), tr("Starting mode")});
        m_list->setRootIsDecorated(false);
        m_list->header()->setSectionResizeMode(QHeaderView::Stretch);
        layout->addWidget(m_list);
        auto *row = new QHBoxLayout;
        layout->addLayout(row);
        m_id = new QComboBox;
        m_id->setObjectName("profileId");
        m_id->setEditable(true);
        m_id->setInsertPolicy(QComboBox::NoInsert);
        m_id->setAccessibleName(tr("Application ID"));
        row->addWidget(m_id, 1);
        m_rule = modeBox();
        m_rule->setObjectName("profileMode");
        m_rule->setAccessibleName(tr("Starting mode"));
        row->addWidget(m_rule);
        auto *add = new QPushButton(tr("Set profile"));
        auto *remove = new QPushButton(tr("Remove"));
        add->setObjectName("setProfile");
        remove->setObjectName("removeProfile");
        remove->setEnabled(false);
        row->addWidget(add);
        row->addWidget(remove);
        connect(add, &QPushButton::clicked, this, &FullscreenSettings::setProfile);
        // Mirror the selected rule into the editor. Empty selection disables removal.
        connect(m_list, &QTreeWidget::currentItemChanged, this, [this, remove](QTreeWidgetItem *item) {
            remove->setEnabled(item);
            if (item) {
                m_id->setCurrentText(item->text(0));
                m_rule->setCurrentIndex(item->data(1, Qt::UserRole).toBool());
            }
        });
        // Remove only the selected profile from the working copy.
        connect(remove, &QPushButton::clicked, this, [this] {
            if (auto *item = m_list->currentItem()) {
                m_values.profiles.remove(item->text(0));
                refreshRules();
                markAsChanged();
            }
        });
        m_clear = new QCheckBox(tr("Forget saved choices when I click Apply"));
        page->addWidget(m_clear);
        connect(m_clear, &QCheckBox::toggled, this, &KCModule::markAsChanged);
        connect(m_mode, &QComboBox::currentIndexChanged, this, &KCModule::markAsChanged);
    }

    /**
     * @brief Populate controls using the current on-disk preferences.
     * @post Discards pending edits and displays the current KDE shortcut.
     */
    void load() override
    {
        auto values = Preferences::load();
        const auto keys = KGlobalAccel::self()->globalShortcut("kwin", "FullscreenPrevious");
        if (!keys.isEmpty()) {
            values.shortcut = keys.first().toString(QKeySequence::PortableText);
        }
        populate(values);
        setNeedsSave(false);
    }

    /**
     * @brief Stage the built-in defaults without deleting mode history.
     * @post The user can still cancel or reset before writing any changes.
     */
    void defaults() override
    {
        populate(Preferences{});
        markAsChanged();
    }

    /**
     * @brief Validate the selected shortcut and persist the controls.
     * @post On success, KWin receives a reload signal. Conflicts and write
     *       failures leave the editor dirty and display a diagnostic.
     */
    void save() override
    {
        const auto key = m_shortcut->keySequence();
        const auto active = KGlobalAccel::self()->globalShortcut("kwin", "FullscreenPrevious");
        if (key.isEmpty() || (!active.contains(key) && !KGlobalAccel::isGlobalShortcutAvailable(key))) {
            QMessageBox::warning(widget(), tr("Shortcut unavailable"),
                                 tr("Choose a shortcut that is not already assigned."));
            return;
        }
        m_values.shortcut = key.toString(QKeySequence::PortableText);
        m_values.confined = m_mode->currentIndex() == 1;
        m_values.remember = m_remember->isChecked();
        m_values.persist = m_persist->isChecked();
        m_values.followTiles = m_tiles->isChecked();
        m_values.moveLocked = m_move->isChecked();
        m_values.resizeLocked = m_resize->isChecked();
        m_values.showLock = m_lock->isChecked();
        m_values.notify = m_notify->isChecked();
        if (!m_values.save(m_clear->isChecked())) {
            QMessageBox::warning(widget(), tr("Could not save"), Preferences::path());
            return;
        }
        QDBusConnection::sessionBus().send(QDBusMessage::createSignal(
            "/TileFullscreen", "org.kde.TileFullscreen", "PreferencesChanged"));
        populate(Preferences::load());
        setNeedsSave(false);
    }

private:
    /**
     * @brief Create a selector whose indices match the stored boolean mode.
     * @return New selector ready for ownership by a layout.
     */
    QComboBox *modeBox() const
    {
        auto *box = new QComboBox;
        box->addItems({tr("Entire monitor"), tr("Previous window size")});
        return box;
    }

    /**
     * @brief Add a checkbox to the main form and track changes.
     * @param[in] form Destination layout.
     * @param[in] label User-facing option text.
     * @return Checkbox owned by the module's widget.
     */
    QCheckBox *option(QFormLayout *form, const QString &label)
    {
        auto *box = new QCheckBox(label);
        form->addRow(box);
        connect(box, &QCheckBox::toggled, this, &KCModule::markAsChanged);
        return box;
    }

    /**
     * @brief Refresh all controls and suggest known application IDs.
     * @param[in] values Preferences to use as the working copy.
     * @post Pending history deletion is cleared. No configuration is written.
     */
    void populate(const Preferences &values)
    {
        m_values = values;
        m_mode->setCurrentIndex(values.confined);
        m_remember->setChecked(values.remember);
        m_persist->setEnabled(values.remember);
        m_persist->setChecked(values.persist);
        m_tiles->setChecked(values.followTiles);
        m_move->setChecked(values.moveLocked);
        m_resize->setChecked(values.resizeLocked);
        m_lock->setChecked(values.showLock);
        m_notify->setChecked(values.notify);
        m_shortcut->setKeySequence(QKeySequence::fromString(values.shortcut, QKeySequence::PortableText));
        m_clear->setChecked(false);
        m_clear->setEnabled(!values.saved.isEmpty());
        QStringList ids = values.saved.keys() + values.profiles.keys();
        ids.append({"brave-browser", "firefox", "vlc", "steam"});
        ids.removeDuplicates();
        m_id->clear();
        m_id->addItems(ids);
        refreshRules();
    }

    /**
     * @brief Add or replace the normalized ID from the profile editor.
     * @post Valid entries appear in the working table. Empty IDs are ignored.
     */
    void setProfile()
    {
        const auto id = Preferences::key(m_id->currentText());
        if (!id.isEmpty()) {
            m_values.profiles.insert(id, m_rule->currentIndex() == 1);
            refreshRules();
            markAsChanged();
        }
    }

    /**
     * @brief Rebuild the visible rows from the working copy.
     * @post Each normalized ID appears once, ordered by name.
     */
    void refreshRules()
    {
        m_list->clear();
        for (auto it = m_values.profiles.cbegin(); it != m_values.profiles.cend(); ++it) {
            auto *item = new QTreeWidgetItem(m_list, {it.key(), m_rule->itemText(it.value())});
            item->setData(1, Qt::UserRole, it.value());
        }
    }

    Preferences m_values; ///< Editable copy of profile mappings.
    QComboBox *m_mode; ///< Initial mode for unmatched applications.
    QKeySequenceEdit *m_shortcut; ///< Global switch captured as one key combination.
    QCheckBox *m_remember; ///< Per-window memory.
    QCheckBox *m_persist; ///< Per-application history.
    QCheckBox *m_tiles; ///< Consult the current KDE tile layout.
    QCheckBox *m_move; ///< Enable the desktop move gesture in locked fullscreen.
    QCheckBox *m_resize; ///< Allow edge drags while locked in fullscreen.
    QCheckBox *m_lock; ///< Draw the current mode on a toggle or confined entry.
    QCheckBox *m_notify; ///< Manual switch feedback.
    QCheckBox *m_clear; ///< Pending history reset.
    QTreeWidget *m_list; ///< Profile table.
    QComboBox *m_id; ///< Editable application ID.
    QComboBox *m_rule; ///< Profile starting mode.
};

K_PLUGIN_CLASS_WITH_JSON(FullscreenSettings, "settings.json")
#include "settings.moc"
