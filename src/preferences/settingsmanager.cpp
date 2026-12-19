#include "preferences/settingsmanager.h"

#include <QDir>

#include "control/control.h"
#include "preferences/upgrade.h"
#include "util/assert.h"

namespace {

/// mobimixxx: fills in what is missing from the player's defaults, so that an
/// older or empty settings file works too. Some defaults of earlier versions
/// were wrong. Those are replaced once, and are the user's from then on.
void applyPlayerDefaults(const UserSettingsPointer& pSettings) {
    UserSettings defaults(QDir(pSettings->getResourcePath())
                                  .filePath(QStringLiteral("skins/mobimixxx/defaults.cfg")));
    const ConfigKey versionKey(QStringLiteral("[mobimixxx]"), QStringLiteral("SettingsVersion"));
    const int version = pSettings->getValue(versionKey, 0);
    const int newVersion = defaults.getValue(versionKey, 0);
    // In which version of the settings each of them was put right
    const QHash<QString, int> replace = {
            {QStringLiteral("keylock"), 5},
            {QStringLiteral("quantize"), 5},
            {QStringLiteral("view"), 6},
            {QStringLiteral("RowHeight"), 6},
            {QStringLiteral("Font"), 6},
            {QStringLiteral("key_colors_enabled"), 6},
    };
    const auto groups = defaults.getGroups();
    for (const auto& group : groups) {
        const auto keys = defaults.getKeysWithGroup(group);
        for (const auto& key : keys) {
            if (!pSettings->exists(key) ||
                    version < replace.value(key.item, 0)) {
                pSettings->setValue(key, defaults.getValueString(key));
            }
        }
    }
    if (version < newVersion) {
        pSettings->setValue(versionKey, newVersion);
    }
}

} // namespace

SettingsManager::SettingsManager(const QString& settingsPath)
        : m_bShouldRescanLibrary(false) {
    // First make sure the settings path exists. If we don't then other parts of
    // Mixxx (such as the library) will produce confusing errors.
    if (!QDir(settingsPath).exists()) {
        QDir().mkpath(settingsPath);
    }

    // Check to see if this is the first time this version of Mixxx is run
    // after an upgrade and make any needed changes.
    Upgrade upgrader;
    m_pSettings = upgrader.versionUpgrade(settingsPath);
    VERIFY_OR_DEBUG_ASSERT(!m_pSettings.isNull()) {
        m_pSettings = UserSettingsPointer(new UserSettings(""));
    }
    m_bShouldRescanLibrary = upgrader.rescanLibrary();
    applyPlayerDefaults(m_pSettings);

    ControlDoublePrivate::setUserConfig(m_pSettings);

#ifdef __BROADCAST__
    m_pBroadcastSettings = BroadcastSettingsPointer(
                               new BroadcastSettings(m_pSettings));
#endif
}

SettingsManager::~SettingsManager() {
    ControlDoublePrivate::setUserConfig(UserSettingsPointer());
}
