#pragma once

#include <QMap>
#include <array>
#include <vector>

#include "effects/backends/effectprocessor.h"
#include "engine/effects/engineeffect.h"
#include "engine/effects/engineeffectparameter.h"
#include "util/class.h"

// mobimixxx: Beat FX of DJM mixers that Mixxx has no effect for. They are
// written from how the effects are described in the mixers' manuals and from
// the well-known techniques behind them (Shepard tones, barber-pole flanging,
// granular time stretching), not from the mixers' code or recordings.

/// A tone that seems to rise without end: voices an octave apart that fade in
/// at the bottom and out at the top.
class MobiusGroupState : public EffectState {
  public:
    static constexpr int kVoices = 9;

    explicit MobiusGroupState(const mixxx::EngineParameters& engineParameters)
            : EffectState(engineParameters) {
    }

    std::array<double, kVoices> phases{};
    double sweep{0}; // 0 to 1, one octave
    CSAMPLE_GAIN level{0};
};

class MobiusEffect : public EffectProcessorImpl<MobiusGroupState> {
  public:
    MobiusEffect() = default;

    static QString getId();
    static EffectManifestPointer getManifest();

    void loadEngineEffectParameters(
            const QMap<QString, EngineEffectParameterPointer>& parameters) override;

    void processChannel(MobiusGroupState* pState,
            const CSAMPLE* pInput,
            CSAMPLE* pOutput,
            const mixxx::EngineParameters& engineParameters,
            const EffectEnableState enableState,
            const GroupFeatureState& groupFeatures) override;

  private:
    EngineEffectParameterPointer m_pPeriod;
    EngineEffectParameterPointer m_pTriangle;
    EngineEffectParameterPointer m_pFalling;
    EngineEffectParameterPointer m_pLevel;

    DISALLOW_COPY_AND_ASSIGN(MobiusEffect);
};

/// A flanger whose sweep never turns around, made in the same way from echoes
/// with delays an octave apart.
class EnigmaJetGroupState : public EffectState {
  public:
    static constexpr int kVoices = 6;

    explicit EnigmaJetGroupState(const mixxx::EngineParameters& engineParameters);

    std::vector<CSAMPLE> left;
    std::vector<CSAMPLE> right;
    std::size_t writePosition{0};
    double sweep{0};
    CSAMPLE_GAIN mix{0};
};

class EnigmaJetEffect : public EffectProcessorImpl<EnigmaJetGroupState> {
  public:
    EnigmaJetEffect() = default;

    static QString getId();
    static EffectManifestPointer getManifest();

    void loadEngineEffectParameters(
            const QMap<QString, EngineEffectParameterPointer>& parameters) override;

    void processChannel(EnigmaJetGroupState* pState,
            const CSAMPLE* pInput,
            CSAMPLE* pOutput,
            const mixxx::EngineParameters& engineParameters,
            const EffectEnableState enableState,
            const GroupFeatureState& groupFeatures) override;

  private:
    EngineEffectParameterPointer m_pPeriod;
    EngineEffectParameterPointer m_pRegen;
    EngineEffectParameterPointer m_pMix;

    DISALLOW_COPY_AND_ASSIGN(EnigmaJetEffect);
};

/// Plays the first half of every period at half speed and the original pitch.
class StretchGroupState : public EffectState {
  public:
    explicit StretchGroupState(const mixxx::EngineParameters& engineParameters);

    std::vector<CSAMPLE> buffer; // interleaved stereo, starts at the period
    std::size_t frame{0};        // since the period started
    // Where in the buffer the two grains that play now began
    std::size_t newerGrain{0};
    std::size_t olderGrain{0};
};

class StretchEffect : public EffectProcessorImpl<StretchGroupState> {
  public:
    StretchEffect() = default;

    static QString getId();
    static EffectManifestPointer getManifest();

    void loadEngineEffectParameters(
            const QMap<QString, EngineEffectParameterPointer>& parameters) override;

    void processChannel(StretchGroupState* pState,
            const CSAMPLE* pInput,
            CSAMPLE* pOutput,
            const mixxx::EngineParameters& engineParameters,
            const EffectEnableState enableState,
            const GroupFeatureState& groupFeatures) override;

  private:
    EngineEffectParameterPointer m_pPeriod;

    DISALLOW_COPY_AND_ASSIGN(StretchEffect);
};

/// Records the first beats after it is switched on and repeats them. A slip
/// roll records again when the length changes, a roll keeps what it has.
class RollGroupState : public EffectState {
  public:
    explicit RollGroupState(const mixxx::EngineParameters& engineParameters);

    void restart() {
        recorded = 0;
        frame = 0;
    }

    std::vector<CSAMPLE> buffer;
    std::size_t recorded{0};
    std::size_t frame{0};
    std::size_t length{0};
};

class RollEffect : public EffectProcessorImpl<RollGroupState> {
  public:
    RollEffect() = default;

    static QString getId();
    static EffectManifestPointer getManifest();

    void loadEngineEffectParameters(
            const QMap<QString, EngineEffectParameterPointer>& parameters) override;

    void processChannel(RollGroupState* pState,
            const CSAMPLE* pInput,
            CSAMPLE* pOutput,
            const mixxx::EngineParameters& engineParameters,
            const EffectEnableState enableState,
            const GroupFeatureState& groupFeatures) override;

  private:
    EngineEffectParameterPointer m_pPeriod;
    EngineEffectParameterPointer m_pSlip;

    DISALLOW_COPY_AND_ASSIGN(RollEffect);
};
