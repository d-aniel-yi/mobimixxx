#include "mobimixxx/gigprofiles.h"

#include "control/controlobject.h"
#include "control/controlproxy.h"
#include "moc_gigprofiles.cpp"

namespace {

const QString kGroup = QStringLiteral("[mobimixxx]");

struct Profile {
    int screen;   // as [mobimixxx],screen
    int hotCues;  // the players' hot cues
};

// XDJ-AZ, CDJ-3000 + DJM, CDJ-2000NXS2 + DJM, XDJ-RX3, XDJ-RX2 / XDJ-RR,
// CDJ-2000 / CDJ-2000NXS
constexpr Profile kProfiles[GigProfiles::kBuiltIn] = {
        {0, 8},
        {5, 8},
        {1, 8},
        {2, 8},
        {3, 8},
        {4, 3},
};

// What MY GIG keeps besides the screen: the player and browse settings
const char* const kKept[] = {
        "browse_style",
        "browse_categories",
        "browse_menu",
        "browse_columns",
        "sub_column",
        "browse_touch",
        "info_source",
        "background",
        "waveform_divisions",
        "show_preview",
        "hotcue_gate",
        "hotcue_color",
        "hotcue_auto_load",
        "quantize_beat",
        "auto_cue",
        "auto_cue_level",
        "smart_cue",
        "play_mode",
        "load_lock",
        "jog_bend",
        "vinyl_start",
        "vinyl_brake",
        "vinyl_adjust",
        "xfader_curve",
        "fader_curve",
        "talkover",
        "touch_pads",
        "gig_match",
};

ConfigKey slotKey(int profile, const QString& item) {
    return ConfigKey(QStringLiteral("[mobimixxx_gig_%1]").arg(profile - GigProfiles::kBuiltIn + 1), item);
}

} // namespace

GigProfiles::GigProfiles(UserSettingsPointer pConfig, QObject* pParent)
        : QObject(pParent),
          m_pConfig(pConfig) {
    const auto make = [this](const char* name, double value, bool persist) {
        m_controls.push_back(std::make_unique<ControlObject>(
                ConfigKey(kGroup, QString::fromLatin1(name)), true, false, persist, value));
        return m_controls.back().get();
    };
    // -1: none chosen
    m_pProfile = make("gig_profile", -1, true);
    m_pMatch = make("gig_match", 0, true);
    // Set to a MY GIG profile's number to keep the settings in it
    m_pSave = make("gig_save", -1, false);
    // For the decks and the mapping
    m_pStemsAllowed = make("stems_allowed", 1, false);
    m_pHotcueLimit = make("hotcue_limit", 0, false);
    for (int slot = 0; slot < kCustom; ++slot) {
        const int profile = kBuiltIn + slot;
        auto* pSaved = make(QStringLiteral("gig_saved_%1").arg(slot + 1).toLatin1().constData(),
                m_pConfig->getValue(slotKey(profile, QStringLiteral("saved")), 0),
                false);
        m_saved.push_back(pSaved);
    }
    connect(m_pProfile, &ControlObject::valueChanged, this, [this](double value) {
        choose(static_cast<int>(value));
    });
    connect(m_pMatch, &ControlObject::valueChanged, this, [this](double) { applyLimits(); });
    m_pScreen = std::make_unique<ControlProxy>(kGroup, QStringLiteral("screen"), this);
    m_pScreen->connectValueChanged(this, [this](double) { applyLimits(); });
    connect(m_pSave, &ControlObject::valueChanged, this, [this](double value) {
        if (value >= 0) {
            save(static_cast<int>(value));
            m_pSave->set(-1);
        }
    });
    applyLimits();
}

GigProfiles::~GigProfiles() = default;

void GigProfiles::choose(int profile) {
    if (profile >= kBuiltIn && profile < kBuiltIn + kCustom) {
        if (m_pConfig->getValue(slotKey(profile, QStringLiteral("saved")), 0) == 0) {
            return;
        }
        const double screen = m_pConfig->getValue(slotKey(profile, QStringLiteral("screen")), 0.0);
        ControlProxy(kGroup, QStringLiteral("screen")).set(screen);
        // After the screen, which sets its own BROWSE
        for (const char* item : kKept) {
            const QString name = QString::fromLatin1(item);
            const QString value = m_pConfig->getValueString(slotKey(profile, name));
            if (!value.isEmpty()) {
                ControlProxy(kGroup, name).set(value.toDouble());
            }
        }
    } else if (profile >= 0 && profile < kBuiltIn) {
        ControlProxy(kGroup, QStringLiteral("screen")).set(kProfiles[profile].screen);
    }
    applyLimits();
}

void GigProfiles::save(int profile) {
    if (profile < kBuiltIn || profile >= kBuiltIn + kCustom) {
        return;
    }
    m_pConfig->setValue(slotKey(profile, QStringLiteral("screen")),
            ControlProxy(kGroup, QStringLiteral("screen")).get());
    for (const char* item : kKept) {
        const QString name = QString::fromLatin1(item);
        m_pConfig->setValue(slotKey(profile, name), ControlProxy(kGroup, name).get());
    }
    m_pConfig->setValue(slotKey(profile, QStringLiteral("saved")), 1);
    m_saved[profile - kBuiltIn]->set(1);
    m_pProfile->set(profile);
}

void GigProfiles::applyLimits() {
    // The limits of the players on SCREEN, however it was chosen
    const bool match = m_pMatch->get() > 0;
    const int screen = static_cast<int>(m_pScreen->get());
    int hotCues = 0;
    for (const auto& known : kProfiles) {
        if (match && known.screen == screen) {
            hotCues = known.hotCues;
        }
    }
    m_pStemsAllowed->set(match ? 0 : 1);
    m_pHotcueLimit->set(hotCues);
}
