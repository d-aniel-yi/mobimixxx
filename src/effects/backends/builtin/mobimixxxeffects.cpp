#include "effects/backends/builtin/mobimixxxeffects.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace {

constexpr double kPi = std::numbers::pi;
constexpr int kChannels = 2;
constexpr double kDefaultBeatSeconds = 0.5;

// Mobius: the lowest voice starts here and the highest ends 9 octaves higher
constexpr double kMobiusLowestHz = 27.5;
constexpr double kMobiusGain = 0.14;

// Enigma Jet: delays from 0.25 ms to 16 ms
constexpr double kJetShortestSeconds = 0.00025;
constexpr double kJetBufferSeconds = 0.05;
constexpr double kJetMaxRegen = 0.85;

constexpr double kMaxPeriodSeconds = 8.0;
constexpr double kGrainSeconds = 0.06;
constexpr double kGrainSearchSeconds = 0.008;
constexpr double kSeamSeconds = 0.003;

EffectManifestPointer makeManifest(const QString& id,
        const QString& name,
        const QString& description) {
    EffectManifestPointer pManifest(new EffectManifest());
    pManifest->setId(id);
    pManifest->setName(name);
    pManifest->setShortName(name);
    pManifest->setAuthor("mobimixxx");
    pManifest->setVersion("1.0");
    pManifest->setDescription(description);
    return pManifest;
}

void addPeriod(const EffectManifestPointer& pManifest,
        double defaultBeats,
        double maxBeats,
        const QString& description) {
    EffectManifestParameterPointer period = pManifest->addParameter();
    period->setId("period");
    period->setName(QObject::tr("Period"));
    period->setShortName(QObject::tr("Period"));
    period->setDescription(description);
    period->setValueScaler(EffectManifestParameter::ValueScaler::Logarithmic);
    period->setUnitsHint(EffectManifestParameter::UnitsHint::Beats);
    period->setRange(1 / 16.0, defaultBeats, maxBeats);
}

void addToggle(const EffectManifestPointer& pManifest,
        const QString& id,
        const QString& name,
        const QString& description) {
    EffectManifestParameterPointer toggle = pManifest->addParameter();
    toggle->setId(id);
    toggle->setName(name);
    toggle->setShortName(name);
    toggle->setDescription(description);
    toggle->setValueScaler(EffectManifestParameter::ValueScaler::Toggle);
    toggle->setUnitsHint(EffectManifestParameter::UnitsHint::Unknown);
    toggle->setRange(0, 0, 1);
}

void addAmount(const EffectManifestPointer& pManifest,
        const QString& id,
        const QString& name,
        const QString& description,
        double defaultValue,
        bool linked) {
    EffectManifestParameterPointer amount = pManifest->addParameter();
    amount->setId(id);
    amount->setName(name);
    amount->setShortName(name);
    amount->setDescription(description);
    amount->setValueScaler(EffectManifestParameter::ValueScaler::Linear);
    amount->setUnitsHint(EffectManifestParameter::UnitsHint::Coefficient);
    if (linked) {
        amount->setDefaultLinkType(EffectManifestParameter::LinkType::Linked);
    }
    amount->setRange(0, defaultValue, 1);
}

double periodSeconds(const EngineEffectParameterPointer& pPeriod,
        const GroupFeatureState& groupFeatures) {
    const double beat = groupFeatures.beat_length.has_value()
            ? groupFeatures.beat_length->seconds
            : kDefaultBeatSeconds;
    return std::max(0.005, pPeriod->value() * beat);
}

/// How loud a voice is while it moves from 0 to 1 over the whole range
double voiceGain(double position) {
    const double s = std::sin(kPi * position);
    return s * s;
}

double wrap(double value) {
    return value - std::floor(value);
}

/// Rounds off the jump of a saw wave so that high tones do not alias
double polyBlep(double phase, double step) {
    if (phase < step) {
        const double t = phase / step;
        return t + t - t * t - 1;
    }
    if (phase > 1 - step) {
        const double t = (phase - 1) / step;
        return t * t + t + t + 1;
    }
    return 0;
}

/// Fades out and in around the point where a repeated part starts over, so
/// that it does not click
double seamGain(std::size_t frame, std::size_t length, std::size_t seam) {
    const std::size_t distance = std::min(frame, length - frame);
    return distance < seam ? static_cast<double>(distance) / seam : 1.0;
}

/// Finds where near `ideal` the sound continues most like it does from
/// `previous` on, so that overlapping grains add up instead of cancelling out.
std::size_t findGrain(const CSAMPLE* pBuffer,
        std::size_t ideal,
        std::size_t previous,
        std::size_t recorded,
        std::size_t search) {
    constexpr std::size_t kCompare = 512;
    constexpr std::size_t kSkip = 4;
    if (recorded < kCompare || previous + kCompare > recorded || ideal + kCompare > recorded) {
        return std::min(ideal, recorded);
    }
    const std::size_t first = ideal > search ? ideal - search : 0;
    const std::size_t last = std::min(ideal + search, recorded - kCompare);
    double best = -1;
    std::size_t bestStart = ideal;
    for (std::size_t start = first; start <= last; start += 2) {
        double product = 0;
        double energy = 1e-9;
        for (std::size_t i = 0; i < kCompare; i += kSkip) {
            const double a = pBuffer[(start + i) * kChannels] +
                    pBuffer[(start + i) * kChannels + 1];
            const double b = pBuffer[(previous + i) * kChannels] +
                    pBuffer[(previous + i) * kChannels + 1];
            product += a * b;
            energy += a * a;
        }
        const double match = product / std::sqrt(energy);
        if (match > best) {
            best = match;
            bestStart = start;
        }
    }
    return bestStart;
}

std::size_t framesFor(const mixxx::EngineParameters& engineParameters, double seconds) {
    return static_cast<std::size_t>(seconds * engineParameters.sampleRate());
}

} // namespace

// --- Mobius ---------------------------------------------------------------

QString MobiusEffect::getId() {
    return QStringLiteral("org.mixxx.effects.mobimixxx_mobius");
}

EffectManifestPointer MobiusEffect::getManifest() {
    auto pManifest = makeManifest(getId(),
            QObject::tr("Mobius"),
            QObject::tr("Adds a tone that seems to rise or fall without end."));
    addPeriod(pManifest, 4, 64, QObject::tr("Beats it takes to move by an octave"));
    addToggle(pManifest,
            QStringLiteral("triangle"),
            QObject::tr("Triangle"),
            QObject::tr("A soft triangle wave instead of a sharp saw wave"));
    addToggle(pManifest,
            QStringLiteral("falling"),
            QObject::tr("Falling"),
            QObject::tr("Fall instead of rise"));
    addAmount(pManifest,
            QStringLiteral("level"),
            QObject::tr("Level"),
            QObject::tr("How loud the tone is"),
            0.5,
            true);
    return pManifest;
}

void MobiusEffect::loadEngineEffectParameters(
        const QMap<QString, EngineEffectParameterPointer>& parameters) {
    m_pPeriod = parameters.value("period");
    m_pTriangle = parameters.value("triangle");
    m_pFalling = parameters.value("falling");
    m_pLevel = parameters.value("level");
}

void MobiusEffect::processChannel(MobiusGroupState* pState,
        const CSAMPLE* pInput,
        CSAMPLE* pOutput,
        const mixxx::EngineParameters& engineParameters,
        const EffectEnableState enableState,
        const GroupFeatureState& groupFeatures) {
    if (enableState == EffectEnableState::Enabling) {
        pState->sweep = 0;
        pState->level = 0;
    }
    const double sampleRate = engineParameters.sampleRate();
    const auto frames = engineParameters.framesPerBuffer();
    const bool triangle = m_pTriangle->toBool();
    const double direction = m_pFalling->toBool() ? -1 : 1;
    const double sweepStep = direction /
            (periodSeconds(m_pPeriod, groupFeatures) * sampleRate);

    // Pitch and loudness of the voices change so slowly that once per buffer
    // with a straight line between is enough
    constexpr int kVoices = MobiusGroupState::kVoices;
    const double sweepEnd = pState->sweep + sweepStep * frames;
    std::array<double, kVoices> step;
    std::array<double, kVoices> stepGrowth;
    std::array<double, kVoices> gain;
    std::array<double, kVoices> gainGrowth;
    for (int i = 0; i < kVoices; ++i) {
        const double start = i + pState->sweep;
        const double end = i + sweepEnd;
        step[i] = kMobiusLowestHz * std::exp2(start) / sampleRate;
        stepGrowth[i] = (kMobiusLowestHz * std::exp2(end) / sampleRate - step[i]) / frames;
        gain[i] = voiceGain(std::clamp(start / kVoices, 0.0, 1.0));
        gainGrowth[i] = (voiceGain(std::clamp(end / kVoices, 0.0, 1.0)) - gain[i]) / frames;
    }

    const auto level = static_cast<CSAMPLE_GAIN>(m_pLevel->value());
    const CSAMPLE_GAIN levelStep = (level - pState->level) / frames;
    CSAMPLE_GAIN currentLevel = pState->level;
    for (SINT frame = 0; frame < frames; ++frame) {
        double tone = 0;
        for (int i = 0; i < kVoices; ++i) {
            double& phase = pState->phases[i];
            const double increment = step[i] + stepGrowth[i] * frame;
            phase = wrap(phase + increment);
            const double wave = triangle
                    ? 1.3 * (4 * std::abs(phase - 0.5) - 1)
                    : 2 * phase - 1 - polyBlep(phase, increment);
            tone += wave * (gain[i] + gainGrowth[i] * frame);
        }
        currentLevel += levelStep;
        const auto added = static_cast<CSAMPLE>(tone * kMobiusGain) * currentLevel;
        pOutput[frame * kChannels] = pInput[frame * kChannels] + added;
        pOutput[frame * kChannels + 1] = pInput[frame * kChannels + 1] + added;
    }
    pState->level = level;

    // After an octave every voice is where its neighbour was
    pState->sweep = sweepEnd;
    if (pState->sweep >= 1) {
        pState->sweep -= 1;
        std::rotate(pState->phases.rbegin(), pState->phases.rbegin() + 1, pState->phases.rend());
        // In step with the voice above, so that the sound stays the same
        pState->phases[0] = pState->phases[1] / 2;
    } else if (pState->sweep < 0) {
        pState->sweep += 1;
        std::rotate(pState->phases.begin(), pState->phases.begin() + 1, pState->phases.end());
        pState->phases[kVoices - 1] = wrap(pState->phases[kVoices - 2] * 2);
    }
}

// --- Enigma Jet -----------------------------------------------------------

EnigmaJetGroupState::EnigmaJetGroupState(const mixxx::EngineParameters& engineParameters)
        : EffectState(engineParameters),
          left(framesFor(engineParameters, kJetBufferSeconds)),
          right(framesFor(engineParameters, kJetBufferSeconds)) {
}

QString EnigmaJetEffect::getId() {
    return QStringLiteral("org.mixxx.effects.mobimixxx_enigmajet");
}

EffectManifestPointer EnigmaJetEffect::getManifest() {
    auto pManifest = makeManifest(getId(),
            QObject::tr("Enigma Jet"),
            QObject::tr("A flanger that seems to sweep upwards without end."));
    addPeriod(pManifest, 4, 64, QObject::tr("Beats it takes to move by an octave"));
    addAmount(pManifest,
            QStringLiteral("regen"),
            QObject::tr("Regeneration"),
            QObject::tr("How much of the effect is fed back"),
            0.5,
            false);
    addAmount(pManifest,
            QStringLiteral("mix"),
            QObject::tr("Mix"),
            QObject::tr("How strong the effect is"),
            1,
            true);
    return pManifest;
}

void EnigmaJetEffect::loadEngineEffectParameters(
        const QMap<QString, EngineEffectParameterPointer>& parameters) {
    m_pPeriod = parameters.value("period");
    m_pRegen = parameters.value("regen");
    m_pMix = parameters.value("mix");
}

void EnigmaJetEffect::processChannel(EnigmaJetGroupState* pState,
        const CSAMPLE* pInput,
        CSAMPLE* pOutput,
        const mixxx::EngineParameters& engineParameters,
        const EffectEnableState enableState,
        const GroupFeatureState& groupFeatures) {
    if (enableState == EffectEnableState::Enabling) {
        std::fill(pState->left.begin(), pState->left.end(), CSAMPLE_ZERO);
        std::fill(pState->right.begin(), pState->right.end(), CSAMPLE_ZERO);
        pState->sweep = 0;
        pState->mix = 0;
    }
    const double sampleRate = engineParameters.sampleRate();
    const auto frames = engineParameters.framesPerBuffer();
    const std::size_t size = pState->left.size();
    const double sweepEnd = pState->sweep +
            frames / (periodSeconds(m_pPeriod, groupFeatures) * sampleRate);

    // A shorter delay moves the notches up, so the delays shrink
    constexpr int kVoices = EnigmaJetGroupState::kVoices;
    std::array<double, kVoices> delay;
    std::array<double, kVoices> delayGrowth;
    std::array<double, kVoices> gain;
    std::array<double, kVoices> gainGrowth;
    const auto delayAt = [sampleRate](double position) {
        return kJetShortestSeconds * sampleRate * std::exp2(kVoices - position);
    };
    for (int i = 0; i < kVoices; ++i) {
        const double start = i + pState->sweep;
        const double end = i + sweepEnd;
        delay[i] = delayAt(start);
        delayGrowth[i] = (delayAt(end) - delay[i]) / frames;
        gain[i] = voiceGain(std::clamp(start / kVoices, 0.0, 1.0));
        gainGrowth[i] = (voiceGain(std::clamp(end / kVoices, 0.0, 1.0)) - gain[i]) / frames;
    }
    // The gains of all voices add up to half their number
    constexpr double kNormalize = 2.0 / kVoices;

    const double regen = m_pRegen->value() * kJetMaxRegen;
    const auto mix = static_cast<CSAMPLE_GAIN>(m_pMix->value());
    const CSAMPLE_GAIN mixStep = (mix - pState->mix) / frames;
    CSAMPLE_GAIN currentMix = pState->mix;
    const auto read = [size](const std::vector<CSAMPLE>& buffer, double position) {
        if (position < 0) {
            position += static_cast<double>(size);
        }
        const auto index = static_cast<std::size_t>(position);
        const double fraction = position - static_cast<double>(index);
        return buffer[index % size] * (1 - fraction) + buffer[(index + 1) % size] * fraction;
    };
    for (SINT frame = 0; frame < frames; ++frame) {
        double wetLeft = 0;
        double wetRight = 0;
        for (int i = 0; i < kVoices; ++i) {
            const double position = static_cast<double>(pState->writePosition) -
                    std::max(2.0, delay[i] + delayGrowth[i] * frame);
            const double voice = gain[i] + gainGrowth[i] * frame;
            wetLeft += read(pState->left, position) * voice;
            wetRight += read(pState->right, position) * voice;
        }
        wetLeft *= kNormalize;
        wetRight *= kNormalize;
        const CSAMPLE inLeft = pInput[frame * kChannels];
        const CSAMPLE inRight = pInput[frame * kChannels + 1];
        pState->left[pState->writePosition] = static_cast<CSAMPLE>(inLeft - wetLeft * regen);
        pState->right[pState->writePosition] = static_cast<CSAMPLE>(inRight - wetRight * regen);
        pState->writePosition = (pState->writePosition + 1) % size;
        currentMix += mixStep;
        // Dry and wet together stay about as loud as the dry signal
        const CSAMPLE_GAIN scale = 1 / (1 + 0.4f * currentMix);
        pOutput[frame * kChannels] =
                (inLeft - static_cast<CSAMPLE>(wetLeft) * currentMix) * scale;
        pOutput[frame * kChannels + 1] =
                (inRight - static_cast<CSAMPLE>(wetRight) * currentMix) * scale;
    }
    pState->mix = mix;
    pState->sweep = wrap(sweepEnd);
}

// --- Stretch --------------------------------------------------------------

StretchGroupState::StretchGroupState(const mixxx::EngineParameters& engineParameters)
        : EffectState(engineParameters),
          buffer(framesFor(engineParameters, kMaxPeriodSeconds) * kChannels) {
}

QString StretchEffect::getId() {
    return QStringLiteral("org.mixxx.effects.mobimixxx_stretch");
}

EffectManifestPointer StretchEffect::getManifest() {
    auto pManifest = makeManifest(getId(),
            QObject::tr("Stretch"),
            QObject::tr("Plays the first half of every period at half speed, "
                        "without changing the pitch."));
    pManifest->setEffectRampsFromDry(false);
    addPeriod(pManifest, 1, 32, QObject::tr("Beats after which it catches up"));
    return pManifest;
}

void StretchEffect::loadEngineEffectParameters(
        const QMap<QString, EngineEffectParameterPointer>& parameters) {
    m_pPeriod = parameters.value("period");
}

void StretchEffect::processChannel(StretchGroupState* pState,
        const CSAMPLE* pInput,
        CSAMPLE* pOutput,
        const mixxx::EngineParameters& engineParameters,
        const EffectEnableState enableState,
        const GroupFeatureState& groupFeatures) {
    if (enableState == EffectEnableState::Enabling) {
        pState->frame = 0;
    }
    const auto frames = engineParameters.framesPerBuffer();
    const std::size_t length = std::clamp(
            framesFor(engineParameters, periodSeconds(m_pPeriod, groupFeatures)),
            std::size_t{64},
            pState->buffer.size() / kChannels);
    // Two grains overlap all the time. Each plays at normal speed from about
    // where the slow position was when it began.
    const std::size_t search = framesFor(engineParameters, kGrainSearchSeconds);
    const std::size_t seam = std::max<std::size_t>(
            1, std::min(framesFor(engineParameters, kSeamSeconds), length / 4));
    const std::size_t hop = std::max<std::size_t>(
            1, std::min(framesFor(engineParameters, kGrainSeconds / 2), length / 4));
    for (SINT frame = 0; frame < frames; ++frame) {
        if (pState->frame >= length) {
            pState->frame = 0;
        }
        const std::size_t now = pState->frame;
        CSAMPLE* pBuffer = pState->buffer.data();
        pBuffer[now * kChannels] = pInput[frame * kChannels];
        pBuffer[now * kChannels + 1] = pInput[frame * kChannels + 1];

        const std::size_t within = now % hop;
        if (now == 0) {
            pState->newerGrain = 0;
            pState->olderGrain = 0;
        } else if (within == 0) {
            pState->olderGrain = pState->newerGrain + hop;
            pState->newerGrain = findGrain(
                    pBuffer, now / 2, pState->olderGrain, now, search);
        }
        const double fade = 0.5 - 0.5 * std::cos(kPi * static_cast<double>(within) / hop);
        const double gain = seamGain(now, length, seam);
        const std::size_t newer = pState->newerGrain + within;
        const std::size_t older = pState->olderGrain + within;
        for (int channel = 0; channel < kChannels; ++channel) {
            pOutput[frame * kChannels + channel] = static_cast<CSAMPLE>(
                    (pBuffer[std::min(newer, now) * kChannels + channel] * fade +
                            pBuffer[std::min(older, now) * kChannels + channel] * (1 - fade)) *
                    gain);
        }
        ++pState->frame;
    }
}

// --- Roll -----------------------------------------------------------------

RollGroupState::RollGroupState(const mixxx::EngineParameters& engineParameters)
        : EffectState(engineParameters),
          buffer(framesFor(engineParameters, kMaxPeriodSeconds) * kChannels) {
}

QString RollEffect::getId() {
    return QStringLiteral("org.mixxx.effects.mobimixxx_roll");
}

EffectManifestPointer RollEffect::getManifest() {
    auto pManifest = makeManifest(getId(),
            QObject::tr("Roll"),
            QObject::tr("Repeats the beats that play when it is switched on."));
    pManifest->setEffectRampsFromDry(false);
    addPeriod(pManifest, 1, 16, QObject::tr("Beats to repeat"));
    addToggle(pManifest,
            QStringLiteral("slip"),
            QObject::tr("Slip"),
            QObject::tr("Record again when the length changes"));
    return pManifest;
}

void RollEffect::loadEngineEffectParameters(
        const QMap<QString, EngineEffectParameterPointer>& parameters) {
    m_pPeriod = parameters.value("period");
    m_pSlip = parameters.value("slip");
}

void RollEffect::processChannel(RollGroupState* pState,
        const CSAMPLE* pInput,
        CSAMPLE* pOutput,
        const mixxx::EngineParameters& engineParameters,
        const EffectEnableState enableState,
        const GroupFeatureState& groupFeatures) {
    const auto frames = engineParameters.framesPerBuffer();
    const std::size_t length = std::clamp(
            framesFor(engineParameters, periodSeconds(m_pPeriod, groupFeatures)),
            std::size_t{64},
            pState->buffer.size() / kChannels);
    if (enableState == EffectEnableState::Enabling) {
        pState->restart();
    } else if (length != pState->length) {
        // The tempo fader also changes the length a little. Only the beat
        // buttons change it by this much.
        const double ratio = static_cast<double>(length) / std::max<std::size_t>(1, pState->length);
        const bool newBeats = ratio > 1.2 || ratio < 0.8;
        if (newBeats && (m_pSlip->toBool() || length > pState->recorded)) {
            pState->restart();
        }
    }
    pState->length = length;

    const std::size_t seam = std::max<std::size_t>(
            1, std::min(framesFor(engineParameters, kSeamSeconds), length / 4));
    for (SINT frame = 0; frame < frames; ++frame) {
        CSAMPLE* pBuffer = pState->buffer.data();
        if (pState->recorded < length) {
            for (int channel = 0; channel < kChannels; ++channel) {
                const CSAMPLE sample = pInput[frame * kChannels + channel];
                pBuffer[pState->recorded * kChannels + channel] = sample;
                pOutput[frame * kChannels + channel] = sample;
            }
            ++pState->recorded;
            pState->frame = 0;
            continue;
        }
        pState->frame %= length;
        const double gain = seamGain(pState->frame, length, seam);
        for (int channel = 0; channel < kChannels; ++channel) {
            pOutput[frame * kChannels + channel] = static_cast<CSAMPLE>(
                    pBuffer[pState->frame * kChannels + channel] * gain);
        }
        ++pState->frame;
    }
}
