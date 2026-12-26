#pragma once

#include <QObject>
#include <memory>
#include <vector>

#include "preferences/usersettings.h"

class ControlObject;
class ControlProxy;

/// mobimixxx: GIG PROFILE, one touch to practise for the players at a gig.
///
/// A profile sets SCREEN (and with it BROWSE). With MATCH THE PLAYERS on, it
/// also leaves out what those players do not have: stems (no AlphaTheta
/// standalone player plays them) and the hot cues past the players' own
/// (8, or 3 on a CDJ-2000 or CDJ-2000NXS). MY GIG 1 and 2 keep the screen,
/// browse and player settings as they were when saved.
class GigProfiles : public QObject {
    Q_OBJECT
  public:
    GigProfiles(UserSettingsPointer pConfig, QObject* pParent);
    ~GigProfiles() override;

    /// The built-in profiles, then MY GIG 1 and 2
    static constexpr int kBuiltIn = 6;
    static constexpr int kCustom = 2;

  private:
    void choose(int profile);
    void save(int profile);
    void applyLimits();

    const UserSettingsPointer m_pConfig;
    std::vector<std::unique_ptr<ControlObject>> m_controls;
    ControlObject* m_pProfile{nullptr};
    ControlObject* m_pMatch{nullptr};
    ControlObject* m_pSave{nullptr};
    ControlObject* m_pStemsAllowed{nullptr};
    ControlObject* m_pHotcueLimit{nullptr};
    std::vector<ControlObject*> m_saved;
    std::unique_ptr<ControlProxy> m_pScreen;
};
