:::writing-placeholder:::
```cpp
#include "PluginProcessor.h"
#include "KorgKsfReader.h"
#include "PluginEditor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace
{
    constexpr double kTwoPi = 6.28318530717958647692;

    void writeBe32(std::vector<uint8_t>& out, uint32_t v)
    {
        out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
        out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
        out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
        out.push_back(static_cast<uint8_t>(v & 0xFFu));
    }

    void writeVarLen(std::vector<uint8_t>& out, uint32_t value)
    {
        uint32_t buffer = value & 0x7Fu;

        while ((value >>= 7) > 0)
        {
            buffer <<= 8;
            buffer |= ((value & 0x7Fu) | 0x80u);
        }

        while (true)
        {
            out.push_back(static_cast<uint8_t>(buffer & 0xFFu));

            if (buffer & 0x80u)
                buffer >>= 8;
            else
                break;
        }
    }

    uint32_t readBe32(const uint8_t* p)
    {
        return (static_cast<uint32_t>(p[0]) << 24) |
               (static_cast<uint32_t>(p[1]) << 16) |
               (static_cast<uint32_t>(p[2]) << 8) |
               static_cast<uint32_t>(p[3]);
    }

    uint16_t readBe16(const uint8_t* p)
    {
        return static_cast<uint16_t>(
            (static_cast<uint16_t>(p[0]) << 8) |
            static_cast<uint16_t>(p[1]));
    }
}

// ============================================================
// PARAMETERS
// ============================================================

juce::AudioProcessorValueTreeState::ParameterLayout
SazarAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "gain", 1 }, "Gain",
        juce::NormalisableRange<float>(0.0f, 2.0f, 0.01f), 1.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "pan", 1 }, "Pan",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "delayMix", 1 }, "Delay Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.22f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "reverbMix", 1 }, "Reverb Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.25f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "distortion", 1 }, "Distortion",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "chorusMix", 1 }, "Chorus",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.18f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "slidePitch", 1 }, "Slide Pitch",
        juce::NormalisableRange<float>(-4.0f, 4.0f, 0.01f), 0.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "quarterToneE", 1 }, "E Quarter-Tone",
        juce::NormalisableRange<float>(-50.0f, 50.0f, 1.0f), -50.0f));

    return { params.begin(), params.end() };
}

// ============================================================
// CONSTRUCTOR
// ============================================================

SazarAudioProcessor::SazarAudioProcessor()
    : AudioProcessor(
        BusesProperties().withOutput(
            "Output",
            juce::AudioChannelSet::stereo(),
            true)),
      apvts(*this, nullptr, "SAZAR_STATE", createParameterLayout())
{
    gainParam = apvts.getRawParameterValue("gain");
    panParam = apvts.getRawParameterValue("pan");
    delayMixParam = apvts.getRawParameterValue("delayMix");
    reverbMixParam = apvts.getRawParameterValue("reverbMix");
    distortionParam = apvts.getRawParameterValue("distortion");
    chorusMixParam = apvts.getRawParameterValue("chorusMix");
    slidePitchParam = apvts.getRawParameterValue("slidePitch");
    quarterToneEParam = apvts.getRawParameterValue("quarterToneE");

    for (auto& n : activeNoteCounts)
        n.store(0);

    heldLeftNotes.fill(false);
    lastAccompChordNotes.fill(-1);
    centsPerNote.fill(0.0f);

    voices.resize(24);

    applyOrientalScale(OrientalScaleId::Hijaz);
}

// ============================================================
// AUDIO PREPARATION
// ============================================================

void SazarAudioProcessor::prepareToPlay(
    double sampleRate,
    int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    const size_t blockFrames =
        static_cast<size_t>(std::max(1, samplesPerBlock));

    renderBufferStereo.assign(blockFrames * 2U, 0.0f);

    const size_t maxDelay =
        static_cast<size_t>(currentSampleRate * 1.2) + 8;

    delayBufferL.assign(maxDelay, 0.0f);
    delayBufferR.assign(maxDelay, 0.0f);

    delayWriteIdx = 0;

    const size_t maxChorus =
        static_cast<size_t>(currentSampleRate * 0.08) + 8;

    chorusBufferL.assign(maxChorus, 0.0f);
    chorusBufferR.assign(maxChorus, 0.0f);

    chorusWriteIdx = 0;
    chorusLfoPhase = 0.0;

    const size_t combLen =
        static_cast<size_t>(currentSampleRate * 0.045) + 8;

    combL.assign(combLen, 0.0f);
    combR.assign(combLen, 0.0f);

    combIdx = 0;

    for (auto& v : voices)
    {
        v.active = false;
        v.releasing = false;
        v.env = 0.0;
        v.zoneSamples.reset();
    }

    for (auto& n : activeNoteCounts)
        n.store(0);

    heldLeftNotes.fill(false);

    activeChordRoot = -1;
    activeChordSize = 0;

    lastAccompBassNote = -1;
    lastAccompChordNotes.fill(-1);

    accompStepPhaseSamples = 0.0;
    accompBeatStep = 0;

    rhythmPhaseSamples = 0.0;
    rhythmStep = 0;

    drumPlayPos = 0.0;
    drumPlayGain = 0.0f;
}

void SazarAudioProcessor::releaseResources()
{
    panicAllNotesOff();
}

bool SazarAudioProcessor::isBusesLayoutSupported(
    const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::mono()
        || layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

// ============================================================
// ORIENTAL SCALE
// ============================================================

double SazarAudioProcessor::getSemitoneOffsetForNote(
    int midiNote) const noexcept
{
    const int pc = ((midiNote % 12) + 12) % 12;

    return static_cast<double>(
        centsPerNote[static_cast<size_t>(pc)]) / 100.0;
}

float SazarAudioProcessor::getNoteClassCents(
    int pitchClass0To11) const noexcept
{
    if (pitchClass0To11 < 0 || pitchClass0To11 >= 12)
        return 0.0f;

    return centsPerNote[static_cast<size_t>(pitchClass0To11)];
}

// ============================================================
// NOTE ON - SAMPLE ZONE SELECTION
// ============================================================

void SazarAudioProcessor::triggerNote(
    int midiNote,
    int velocity)
{
    if (midiNote < 0 || midiNote >= 128)
        return;

    ++noteAgeCounter;

    activeNoteCounts[
        static_cast<size_t>(midiNote)].fetch_add(1);

    SynthVoice* chosen = nullptr;

    uint64_t oldestAge = UINT64_MAX;

    for (auto& v : voices)
    {
        if (!v.active)
        {
            chosen = &v;
            break;
        }

        if (v.age < oldestAge)
        {
            oldestAge = v.age;
            chosen = &v;
        }
    }

    if (chosen == nullptr)
        chosen = &voices[0];

    chosen->active = true;
    chosen->releasing = false;

    chosen->midiNote = midiNote;

    chosen->phase = 0.0;
    chosen->phase2 = 0.0;
    chosen->samplePos = 0.0;

    chosen->env = 0.02;

    chosen->velocityGain =
        (static_cast<float>(
            std::clamp(velocity, 1, 127)) / 127.0f) * 0.28f;

    chosen->age = noteAgeCounter;

    chosen->zoneSamples.reset();

    chosen->zoneRootKey = 60;
    chosen->zoneSampleRate = 44100;

    chosen->zoneLoopStart = 0;
    chosen->zoneLoopEnd = 0;

    chosen->zoneLooping = false;

    if (const auto* zone =
        sampleZoneEngine.findZone(midiNote, velocity))
    {
        chosen->zoneSamples = zone->samples;

        chosen->zoneRootKey = zone->rootKey;
        chosen->zoneSampleRate = zone->sampleRate;

        chosen->zoneLoopStart = zone->loopStart;
        chosen->zoneLoopEnd = zone->loopEnd;

        chosen->zoneLooping = zone->looping;
    }
}

void SazarAudioProcessor::releaseNote(int midiNote)
{
    if (midiNote < 0 || midiNote >= 128)
        return;

    auto& cnt = activeNoteCounts[
        static_cast<size_t>(midiNote)];

    if (cnt.load() > 0)
        cnt.fetch_sub(1);

    for (auto& v : voices)
    {
        if (v.active &&
            v.midiNote == midiNote &&
            !v.releasing)
        {
            v.releasing = true;
        }
    }
}

// ============================================================
// ACCOMPANIMENT
// ============================================================

void SazarAudioProcessor::updateAccompanimentFromHeldNotes()
{
    int lowestNote = -1;

    std::array<int, 4> notes {};
    int count = 0;

    for (int n = 0; n < 60; ++n)
    {
        if (heldLeftNotes[static_cast<size_t>(n)])
        {
            if (lowestNote < 0)
                lowestNote = n;

            if (count < 4)
                notes[static_cast<size_t>(count++)] = n;
        }
    }

    if (lowestNote < 0 || count < 2)
    {
        activeChordRoot = -1;
        activeChordSize = 0;

        if (lastAccompBassNote >= 0)
        {
            releaseNote(lastAccompBassNote);
            lastAccompBassNote = -1;
        }

        for (int& cn : lastAccompChordNotes)
        {
            if (cn >= 0)
            {
                releaseNote(cn);
                cn = -1;
            }
        }

        return;
    }

    activeChordRoot = lowestNote;
    activeChordSize = count;

    const int d1 = (notes[1] - notes[0] + 120) % 12;

    if (count >= 3)
    {
        const int d2 = (notes[2] - notes[0] + 120) % 12;

        if (d1 == 3 && d2 == 7)
            activeChordIntervals = { 0, 3, 7, 12 };
        else if (d1 == 3 && d2 == 6)
            activeChordIntervals = { 0, 3, 6, 12 };
        else
            activeChordIntervals = { 0, 4, 7, 12 };
    }
    else
    {
        activeChordIntervals =
        {
            0,
            (d1 == 3 ? 3 : 4),
            7,
            12
        };
    }
}

void SazarAudioProcessor::stepAt3Accompaniment(
    size_t numFrames)
{
    if (!autoAccompEnabled.load() ||
        activeChordRoot < 0 ||
        activeChordSize < 2)
        return;

    constexpr double kStepsPerSecond =
        (114.0 / 60.0) * 2.0;

    const double samplesPerStep =
        std::max(1.0, currentSampleRate / kStepsPerSecond);

    accompStepPhaseSamples += static_cast<double>(numFrames);

    while (accompStepPhaseSamples >= samplesPerStep)
    {
        accompStepPhaseSamples -= samplesPerStep;

        if (lastAccompBassNote >= 0)
        {
            releaseNote(lastAccompBassNote);
            lastAccompBassNote = -1;
        }

        for (int& cn : lastAccompChordNotes)
        {
            if (cn >= 0)
            {
                releaseNote(cn);
                cn = -1;
            }
        }

        const int rootPc =
            ((activeChordRoot % 12) + 12) % 12;

        const int bassNote = std::clamp(
            36 + rootPc +
            ((accompBeatStep % 4 == 2) ? 7 : 0),
            24,
            59);

        triggerNote(bassNote, 96);
        lastAccompBassNote = bassNote;

        if (accompBeatStep % 2 == 1 ||
            accompBeatStep % 8 == 0)
        {
            const int baseChordNote =
                std::clamp(60 + rootPc, 48, 84);

            for (int k = 0; k < 3; ++k)
            {
                const int noteToPlay = std::clamp(
                    baseChordNote +
                    activeChordIntervals[static_cast<size_t>(k)],
                    36,
                    96);

                triggerNote(noteToPlay, 74);

                lastAccompChordNotes[
                    static_cast<size_t>(k)] = noteToPlay;
            }
        }

        accompBeatStep = (accompBeatStep + 1) % 8;
    }
}

// ============================================================
// RHYTHM ENGINE
// ============================================================

void SazarAudioProcessor::stepRhythmAndDrum(
    size_t numFrames)
{
    if (rhythmStyle == RhythmStyleId::Off ||
        drumSamples.empty())
        return;

    constexpr double kBpm = 116.0;

    const double samplesPerSixteenth =
        std::max(1.0,
            (currentSampleRate * 60.0) / (kBpm * 4.0));

    rhythmPhaseSamples += static_cast<double>(numFrames);

    static constexpr std::array<float, 16> kMaqsumHits
    {
        1.0f, 0.0f, 0.0f, 0.65f,
        0.0f, 0.0f, 0.85f, 0.0f,
        0.90f, 0.0f, 0.65f, 0.0f,
        0.70f, 0.0f, 0.55f, 0.0f
    };

    static constexpr std::array<float, 16> kSaidiHits
    {
        1.0f, 0.0f, 0.0f, 0.75f,
        0.90f, 0.0f, 0.0f, 0.65f,
        0.95f, 0.0f, 0.70f, 0.0f,
        0.80f, 0.0f, 0.60f, 0.0f
    };

    static constexpr std::array<float, 16> kAyyubHits
    {
        1.0f, 0.0f, 0.75f, 0.0f,
        0.90f, 0.0f, 0.70f, 0.0f,
        1.0f, 0.0f, 0.75f, 0.0f,
        0.90f, 0.0f, 0.75f, 0.0f
    };

    while (rhythmPhaseSamples >= samplesPerSixteenth)
    {
        rhythmPhaseSamples -= samplesPerSixteenth;

        const size_t idx =
            static_cast<size_t>(rhythmStep % 16);

        float hit = 0.0f;

        if (rhythmStyle == RhythmStyleId::Maqsum)
            hit = kMaqsumHits[idx];
        else if (rhythmStyle == RhythmStyleId::Saidi)
            hit = kSaidiHits[idx];
        else if (rhythmStyle == RhythmStyleId::Ayyub)
            hit = kAyyubHits[idx];

        if (hit > 0.05f)
        {
            drumPlayPos = 0.0;
            drumPlayGain = hit * 0.68f;
        }

        ++rhythmStep;
    }
}

// ============================================================
// MIDI IMPORT PLAYBACK
// ============================================================

void SazarAudioProcessor::stepImportedMidi(size_t numFrames)
{
    if (!importedMidiPlaying ||
        importedMidiEvents.empty())
        return;

    const double dt =
        static_cast<double>(numFrames) / currentSampleRate;

    const double prevT = importedMidiClockSec;
    const double nextT = prevT + dt;

    for (auto& ev : importedMidiEvents)
    {
        if (!ev.triggered &&
            ev.timeSec >= prevT &&
            ev.timeSec < nextT)
        {
            ev.triggered = true;
            triggerNote(ev.midiNote, ev.velocity);
        }

        if (ev.triggered &&
            !ev.noteOffSent &&
            nextT >= (ev.timeSec + ev.durationSec))
        {
            ev.noteOffSent = true;
            releaseNote(ev.midiNote);
        }
    }

    importedMidiClockSec = nextT;

    bool anyLeft = false;

    for (const auto& ev : importedMidiEvents)
    {
        if (!ev.noteOffSent)
        {
            anyLeft = true;
            break;
        }
    }

    if (!anyLeft)
    {
        importedMidiClockSec = 0.0;

        for (auto& ev : importedMidiEvents)
        {
            ev.triggered = false;
            ev.noteOffSent = false;
        }
    }
}

// ============================================================
// AUDIO RENDERING + SAMPLE ZONE ENGINE
// ============================================================

void SazarAudioProcessor::renderAudioAndEffects(
    size_t numFrames,
    float gain,
    float pan,
    float delayMix,
    float reverbMix,
    float drive,
    float chorusMix)
{
    std::fill(
        renderBufferStereo.begin(),
        renderBufferStereo.begin() +
            static_cast<ptrdiff_t>(numFrames * 2U),
        0.0f);

    const double slideSemi =
        static_cast<double>(slidePitchSemitones.load());

    const double drumRateRatio =
        drumSampleRate > 0
        ? static_cast<double>(drumSampleRate) / currentSampleRate
        : 1.0;

    for (size_t i = 0; i < numFrames; ++i)
    {
        float synthSample = 0.0f;

        for (auto& v : voices)
        {
            if (!v.active)
                continue;

            if (!v.releasing)
            {
                v.env += (1.0 - v.env) * 0.02;
            }
            else
            {
                v.env *= 0.9993;

                if (v.env < 0.0008)
                {
                    v.active = false;
                    v.releasing = false;
                    v.env = 0.0;
                    v.zoneSamples.reset();
                    continue;
                }
            }

            const double semi =
                getSemitoneOffsetForNote(v.midiNote) +
                slideSemi;

            const double freq =
                440.0 * std::pow(
                    2.0,
                    (static_cast<double>(v.midiNote - 69) +
                     semi) / 12.0);

            const double dPhase =
                (kTwoPi * freq) / currentSampleRate;

            v.phase += dPhase;

            if (v.phase >= kTwoPi)
                v.phase -= kTwoPi;

            v.phase2 += dPhase * 2.0;

            if (v.phase2 >= kTwoPi)
                v.phase2 -= kTwoPi;

            double tone = 0.0;

            switch (builtInVoice)
            {
                case BuiltInVoiceId::Qanun:
                    tone =
                        std::sin(v.phase) * 0.65 +
                        std::sin(v.phase2) * 0.35 +
                        std::sin(v.phase * 3.0) * 0.15;
                    break;

                case BuiltInVoiceId::Oud:
                    tone =
                        std::sin(v.phase) * 0.72 +
                        std::sin(v.phase2) * 0.25 *
                        std::exp(-v.phase * 0.15);
                    break;

                case BuiltInVoiceId::Kawala:
                    tone =
                        std::sin(v.phase) * 0.85 +
                        std::sin(v.phase2) * 0.12;
                    break;

                case BuiltInVoiceId::Saz:
                    tone =
                        std::sin(v.phase) * 0.55 +
                        std::sin(v.phase2) * 0.45 +
                        std::sin(v.phase * 4.0) * 0.2;
                    break;

                case BuiltInVoiceId::Baglama:
                    tone =
                        std::sin(v.phase) * 0.50 +
                        std::sin(v.phase2) * 0.50 +
                        std::sin(v.phase * 3.0) * 0.25;
                    break;

                case BuiltInVoiceId::CustomSample:
                {
                    if (v.zoneSamples &&
                        !v.zoneSamples->empty())
                    {
                        const auto& samples = *v.zoneSamples;

                        const size_t sampleCount = samples.size();

                        const int safeRootKey =
                            std::clamp(v.zoneRootKey, 0, 127);

                        const double rootFrequency =
                            440.0 * std::pow(
                                2.0,
                                (static_cast<double>(safeRootKey - 69)) /
                                12.0);

                        const double pitchRatio =
                            freq / rootFrequency;

                        const double sampleRateRatio =
                            v.zoneSampleRate > 0
                            ? static_cast<double>(v.zoneSampleRate) /
                              currentSampleRate
                            : 1.0;

                        const double step =
                            std::max(
                                0.01,
                                pitchRatio * sampleRateRatio);

                        const int loopStart = std::clamp(
                            v.zoneLoopStart,
                            0,
                            static_cast<int>(sampleCount - 1));

                        const int loopEnd = std::clamp(
                            v.zoneLoopEnd > 0
                                ? v.zoneLoopEnd
                                : static_cast<int>(sampleCount),
                            loopStart + 1,
                            static_cast<int>(sampleCount));

                        const bool validLoop =
                            v.zoneLooping &&
                            loopEnd > loopStart;

                        if (validLoop &&
                            v.samplePos >= static_cast<double>(loopEnd))
                        {
                            const double loopLength =
                                static_cast<double>(
                                    loopEnd - loopStart);

                            v.samplePos =
                                static_cast<double>(loopStart) +
                                std::fmod(
                                    v.samplePos - loopStart,
                                    loopLength);
                        }

                        if (v.samplePos >=
                            static_cast<double>(sampleCount))
                        {
                            v.active = false;
                            v.releasing = false;
                            v.env = 0.0;
                            v.zoneSamples.reset();
                            continue;
                        }

                        const size_t sampleIndex =
                            static_cast<size_t>(v.samplePos);

                        tone = samples[sampleIndex];

                        v.samplePos += step;
                    }
                    else if (!customSample.empty())
                    {
                        const double step =
                            (freq / 261.625565) *
                            (customSampleRate > 0
                                ? static_cast<double>(customSampleRate) /
                                  currentSampleRate
                                : 1.0);

                        const size_t sampleIndex =
                            static_cast<size_t>(v.samplePos) %
                            customSample.size();

                        tone = customSample[sampleIndex];

                        v.samplePos += std::max(0.05, step);
                    }
                    else
                    {
                        tone = std::sin(v.phase) * 0.7;
                    }

                    break;
                }
            }

            synthSample +=
                static_cast<float>(tone * v.env) *
                v.velocityGain;
        }

        if (drumPlayGain > 0.001f &&
            !drumSamples.empty())
        {
            const size_t dIdx =
                static_cast<size_t>(drumPlayPos);

            if (dIdx < drumSamples.size())
            {
                synthSample +=
                    drumSamples[dIdx] * drumPlayGain;

                drumPlayPos += drumRateRatio;
                drumPlayGain *= 0.99985f;
            }
            else
            {
                drumPlayGain = 0.0f;
            }
        }

        if (drive > 0.01f)
        {
            const float k = 1.0f + drive * 8.0f;

            synthSample =
                std::tanh(synthSample * k) /
                std::tanh(k);
        }

        float l = synthSample;
        float r = synthSample;

        if (chorusMix > 0.01f &&
            !chorusBufferL.empty())
        {
            chorusLfoPhase +=
                (kTwoPi * 1.35) / currentSampleRate;

            if (chorusLfoPhase >= kTwoPi)
                chorusLfoPhase -= kTwoPi;

            const double mod =
                (0.5 + 0.5 * std::sin(chorusLfoPhase)) *
                0.018 * currentSampleRate;

            const size_t dSamples = std::min(
                chorusBufferL.size() - 1,
                static_cast<size_t>(mod) + 4);

            const size_t readIdx =
                (chorusWriteIdx +
                 chorusBufferL.size() -
                 dSamples) %
                chorusBufferL.size();

            const float cL = chorusBufferL[readIdx];

            const float cR =
                chorusBufferR[
                    (readIdx + 7) % chorusBufferR.size()];

            chorusBufferL[chorusWriteIdx] = l;
            chorusBufferR[chorusWriteIdx] = r;

            chorusWriteIdx =
                (chorusWriteIdx + 1) %
                chorusBufferL.size();

            l =
                l * (1.0f - chorusMix * 0.5f) +
                cL * (chorusMix * 0.65f);

            r =
                r * (1.0f - chorusMix * 0.5f) +
                cR * (chorusMix * 0.65f);
        }

        if (!delayBufferL.empty())
        {
            const size_t tap = std::min(
                delayBufferL.size() - 1,
                static_cast<size_t>(currentSampleRate * 0.28));

            const size_t rIdx =
                (delayWriteIdx +
                 delayBufferL.size() -
                 tap) %
                delayBufferL.size();

            const float dL = delayBufferL[rIdx];
            const float dR = delayBufferR[rIdx];

            delayBufferL[delayWriteIdx] =
                std::clamp(l + dL * 0.42f, -1.5f, 1.5f);

            delayBufferR[delayWriteIdx] =
                std::clamp(r + dR * 0.42f, -1.5f, 1.5f);

            delayWriteIdx =
                (delayWriteIdx + 1) %
                delayBufferL.size();

            l += dL * delayMix;
            r += dR * delayMix;
        }

        if (!combL.empty())
        {
            const size_t rIdx =
                (combIdx + 1) % combL.size();

            const float revL = combL[rIdx];
            const float revR = combR[rIdx];

            combL[combIdx] = l + revL * 0.55f;
            combR[combIdx] = r + revR * 0.55f;

            combIdx = (combIdx + 1) % combL.size();

            l += revL * reverbMix * 0.5f;
            r += revR * reverbMix * 0.5f;
        }

        const float angle =
            (std::clamp(pan, -1.0f, 1.0f) + 1.0f) *
            0.25f * 3.14159265f;

        const float panL = std::cos(angle);
        const float panR = std::sin(angle);

        renderBufferStereo[i * 2U] =
            std::clamp(l * panL * gain, -1.0f, 1.0f);

        renderBufferStereo[i * 2U + 1U] =
            std::clamp(r * panR * gain, -1.0f, 1.0f);
    }
}

// ============================================================
// PROCESS BLOCK
// ============================================================

void SazarAudioProcessor::processBlock(
    juce::AudioBuffer<float>& buffer,
    juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    for (int ch = 0; ch < numChannels; ++ch)
        buffer.clear(ch, 0, numSamples);

    if (numSamples <= 0)
        return;

    if (slidePitchParam != nullptr)
        slidePitchSemitones.store(slidePitchParam->load());

    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();

        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();

            const int vel =
                std::clamp<int>(msg.getVelocity(), 1, 127);

            if (autoAccompEnabled.load() &&
                note < 60 &&
                note >= 0)
            {
                heldLeftNotes[
                    static_cast<size_t>(note)] = true;

                updateAccompanimentFromHeldNotes();
            }
            else
            {
                triggerNote(note, vel);
            }
        }
        else if (msg.isNoteOff())
        {
            const int note = msg.getNoteNumber();

            if (autoAccompEnabled.load() &&
                note < 60 &&
                note >= 0)
            {
                heldLeftNotes[
                    static_cast<size_t>(note)] = false;

                updateAccompanimentFromHeldNotes();
            }
            else
            {
                releaseNote(note);
            }
        }
        else if (msg.isAllNotesOff() ||
                 msg.isAllSoundOff())
        {
            panicAllNotesOff();
        }
    }

    const size_t frames =
        static_cast<size_t>(numSamples);

    stepAt3Accompaniment(frames);
    stepRhythmAndDrum(frames);
    stepImportedMidi(frames);

    const float gain =
        gainParam != nullptr ? gainParam->load() : 1.0f;

    const float pan =
        panParam != nullptr ? panParam->load() : 0.0f;

    const float delayMix =
        delayMixParam != nullptr ? delayMixParam->load() : 0.22f;

    const float reverbMix =
        reverbMixParam != nullptr ? reverbMixParam->load() : 0.25f;

    const float drive =
        distortionParam != nullptr ? distortionParam->load() : 0.0f;

    const float chorusMix =
        chorusMixParam != nullptr ? chorusMixParam->load() : 0.18f;

    renderAudioAndEffects(
        frames,
        gain,
        pan,
        delayMix,
        reverbMix,
        drive,
        chorusMix);

    if (numChannels == 1)
    {
        auto* outL = buffer.getWritePointer(0);

        for (int i = 0; i < numSamples; ++i)
        {
            outL[i] = 0.5f * (
                renderBufferStereo[
                    static_cast<size_t>(i) * 2U] +
                renderBufferStereo[
                    static_cast<size_t>(i) * 2U + 1U]);
        }
    }
    else if (numChannels >= 2)
    {
        auto* outL = buffer.getWritePointer(0);
        auto* outR = buffer.getWritePointer(1);

        for (int i = 0; i < numSamples; ++i)
        {
            outL[i] =
                renderBufferStereo[
                    static_cast<size_t>(i) * 2U];

            outR[i] =
                renderBufferStereo[
                    static_cast<size_t>(i) * 2U + 1U];
        }
    }
}

// ============================================================
// AUDIO FILE DECODER
// ============================================================

bool SazarAudioProcessor::decodeAudioToMonoBuffer(
    const juce::File& file,
    std::vector<float>& outSamples,
    int& outRate)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(
        fm.createReaderFor(file));

    if (reader == nullptr ||
        reader->lengthInSamples <= 0 ||
        reader->numChannels == 0)
    {
        return false;
    }

    const int n = static_cast<int>(
        std::min<juce::int64>(
            reader->lengthInSamples,
            44100 * 30));

    juce::AudioBuffer<float> tmp(
        static_cast<int>(reader->numChannels),
        n);

    reader->read(&tmp, 0, n, 0, true, true);

    outSamples.assign(
        static_cast<size_t>(n),
        0.0f);

    for (int ch = 0; ch < tmp.getNumChannels(); ++ch)
    {
        const float* src = tmp.getReadPointer(ch);

        for (int i = 0; i < n; ++i)
        {
            outSamples[static_cast<size_t>(i)] +=
                src[i] /
                static_cast<float>(tmp.getNumChannels());
        }
    }

    outRate = static_cast<int>(reader->sampleRate);

    return true;
}

// ============================================================
// SINGLE SAMPLE LOADING
// ============================================================

bool SazarAudioProcessor::loadAudioFile(
    const juce::File& file)
{
    std::vector<float> mono;

    int rate = 44100;

    if (!decodeAudioToMonoBuffer(file, mono, rate) ||
        mono.empty())
    {
        return false;
    }

    customSample = std::move(mono);

    customSampleRate = rate;

    currentSampleName =
        file.getFileNameWithoutExtension();

    builtInVoice = BuiltInVoiceId::CustomSample;

    return true;
}

// ============================================================
// KORG KSF SAMPLE LOADING
// ============================================================

bool loadKsfFile(
    const juce::File& file,
    int rootKey = 60,
    int lowKey = 0,
    int highKey = 127,
    bool looping = true
);
{
    if (!file.existsAsFile())
        return false;

    auto result = sazar::korg::KorgKsfReader::Read(file);

    if (!result.success || result.samples.empty())
        return false;

    sazar::SampleZone zone;

    zone.samples =
        std::make_shared<std::vector<float>>(
            std::move(result.samples));

    zone.rootKey =
        std::clamp(rootKey, 0, 127);

    zone.lowKey =
        std::clamp(lowKey, 0, 127);

    zone.highKey =
        std::clamp(highKey, zone.lowKey, 127);

    zone.lowVelocity = 1;
    zone.highVelocity = 127;

    zone.sampleRate =
        result.sampleRate > 0
        ? result.sampleRate
        : 44100;

    const int sampleCount =
        static_cast<int>(zone.samples->size());

    if (sampleCount <= 0)
        return false;

    zone.loopStart =
        std::clamp(result.loopStart, 0, sampleCount - 1);

    zone.loopEnd =
        std::clamp(
            result.loopEnd > 0
                ? result.loopEnd
                : sampleCount,
            zone.loopStart + 1,
            sampleCount);

    zone.looping =
        looping &&
        zone.loopEnd > zone.loopStart;

    sampleZoneEngine.addZone(zone);

    builtInVoice = BuiltInVoiceId::CustomSample;

    currentSampleName =
        result.sampleName.isNotEmpty()
        ? result.sampleName
        : file.getFileNameWithoutExtension();

    return true;
}

// ============================================================
// SAMPLE ZONE LOADING
// ============================================================

bool SazarAudioProcessor::loadSampleZoneFile(
    const juce::File& file,
    int rootKey,
    int lowKey,
    int highKey,
    int lowVelocity,
    int highVelocity,
    bool looping,
    int loopStart,
    int loopEnd)
{
    if (!file.existsAsFile())
        return false;

    std::vector<float> decoded;

    int sampleRate = 44100;

    if (!decodeAudioToMonoBuffer(
        file,
        decoded,
        sampleRate))
    {
        return false;
    }

    if (decoded.empty())
        return false;

    sazar::SampleZone zone;

    zone.samples =
        std::make_shared<std::vector<float>>(
            std::move(decoded));

    zone.rootKey =
        std::clamp(rootKey, 0, 127);

    zone.lowKey =
        std::clamp(lowKey, 0, 127);

    zone.highKey =
        std::clamp(highKey, zone.lowKey, 127);

    zone.lowVelocity =
        std::clamp(lowVelocity, 1, 127);

    zone.highVelocity =
        std::clamp(highVelocity, zone.lowVelocity, 127);

    zone.sampleRate = sampleRate;

    zone.looping = looping;

    const int sampleCount =
        static_cast<int>(zone.samples->size());

    zone.loopStart =
        std::clamp(loopStart, 0, sampleCount - 1);

    zone.loopEnd =
        std::clamp(
            loopEnd > 0 ? loopEnd : sampleCount,
            zone.loopStart + 1,
            sampleCount);

    sampleZoneEngine.addZone(zone);

    builtInVoice = BuiltInVoiceId::CustomSample;

    currentSampleName =
        file.getFileNameWithoutExtension();

    return true;
}

// ============================================================
// DRUM SAMPLE LOADING
// ============================================================

bool SazarAudioProcessor::loadDrumSampleFile(
    const juce::File& file)
{
    std::vector<float> mono;

    int rate = 44100;

    if (!decodeAudioToMonoBuffer(file, mono, rate) ||
        mono.empty())
    {
        return false;
    }

    drumSamples = std::move(mono);

    drumSampleRate = rate;

    drumSampleName =
        file.getFileNameWithoutExtension();

    if (rhythmStyle == RhythmStyleId::Off)
        rhythmStyle = RhythmStyleId::Maqsum;

    return true;
}

// ============================================================
// AUDIO FOLDER SCANNER
// ============================================================

int SazarAudioProcessor::scanAudioFolder(
    const juce::File& folder)
{
    scannedAudioFiles.clear();

    if (!folder.isDirectory())
        return 0;

    folder.findChildFiles(
        scannedAudioFiles,
        juce::File::findFiles,
        true,
        "*.wav;*.mp3;*.WAV;*.MP3");

    scannedAudioFiles.sort();

    if (!scannedAudioFiles.isEmpty())
        loadAudioFile(scannedAudioFiles.getReference(0));

    return scannedAudioFiles.size();
}

// ============================================================
// MIDI IMPORT
// ============================================================

bool SazarAudioProcessor::importMidiFile(
    const juce::File& file)
{
    juce::MemoryBlock data;

    if (!file.existsAsFile() ||
        !file.loadFileAsData(data) ||
        data.getSize() < 14)
    {
        return false;
    }

    const auto* bytes =
        static_cast<const uint8_t*>(data.getData());

    const size_t sz = data.getSize();

    if (std::memcmp(bytes, "MThd", 4) != 0)
        return false;

    const uint16_t ppq =
        std::max<uint16_t>(1, readBe16(bytes + 12));

    importedMidiEvents.clear();

    size_t pos =
        8 + static_cast<size_t>(readBe32(bytes + 4));

    double secPerTick =
        60.0 / (116.0 * static_cast<double>(ppq));

    while (pos + 8 <= sz)
    {
        const bool isTrack =
            std::memcmp(bytes + pos, "MTrk", 4) == 0;

        const size_t chunkLen =
            static_cast<size_t>(readBe32(bytes + pos + 4));

        pos += 8;

        if (pos + chunkLen > sz)
            break;

        if (!isTrack)
        {
            pos += chunkLen;
            continue;
        }

        size_t tPos = pos;
        const size_t tEnd = pos + chunkLen;

        double curSec = 0.0;

        uint8_t runningStatus = 0;

        while (tPos < tEnd)
        {
            uint32_t delta = 0;

            for (int k = 0; k < 4 && tPos < tEnd; ++k)
            {
                const uint8_t b = bytes[tPos++];

                delta = (delta << 7) | (b & 0x7Fu);

                if ((b & 0x80u) == 0)
                    break;
            }

            curSec +=
                static_cast<double>(delta) * secPerTick;

            if (tPos >= tEnd)
                break;

            uint8_t status = bytes[tPos];

            if (status & 0x80u)
            {
                runningStatus = status;
                ++tPos;
            }
            else
            {
                status = runningStatus;
            }

            if (status == 0xFFu)
            {
                if (tPos + 1 >= tEnd)
                    break;

                const uint8_t metaType = bytes[tPos++];

                const size_t mLen = bytes[tPos++];

                if (metaType == 0x51u &&
                    mLen == 3 &&
                    tPos + 3 <= tEnd)
                {
                    const uint32_t usPerQuarter =
                        (static_cast<uint32_t>(bytes[tPos]) << 16) |
                        (static_cast<uint32_t>(bytes[tPos + 1]) << 8) |
                        static_cast<uint32_t>(bytes[tPos + 2]);

                    secPerTick =
                        (static_cast<double>(usPerQuarter) * 1e-6) /
                        static_cast<double>(ppq);
                }

                tPos = std::min(tEnd, tPos + mLen);
            }
            else if ((status & 0xF0u) == 0x90u &&
                     tPos + 1 < tEnd)
            {
                const int note = bytes[tPos++];
                const int vel = bytes[tPos++];

                if (vel > 0)
                {
                    importedMidiEvents.push_back(
                        { curSec, note, vel, 0.25, false, false });
                }
            }
            else if ((status & 0xF0u) == 0x80u &&
                     tPos + 1 < tEnd)
            {
                tPos += 2;
            }
            else
            {
                if (tPos < tEnd &&
                    (bytes[tPos] & 0x80u) == 0)
                {
                    ++tPos;
                }
            }
        }

        pos += chunkLen;
    }

    importedMidiClockSec = 0.0;

    importedMidiPlaying =
        !importedMidiEvents.empty();

    return importedMidiPlaying;
}

// ============================================================
// MIDI EXPORT
// ============================================================

bool SazarAudioProcessor::exportRhythmToMidiFile(
    const juce::File& file)
{
    std::vector<uint8_t> track;

    const int baseNote =
        activeChordRoot >= 0 ? activeChordRoot : 60;

    const std::array<int, 5> pattern
    {
        0, 3, 7, 10, 12
    };

    for (int step = 0; step < 16; ++step)
    {
        const int note = std::clamp(
            baseNote +
            pattern[static_cast<size_t>(step) %
                    pattern.size()],
            24,
            96);

        const uint32_t deltaOn =
            step == 0 ? 0u : 120u;

        writeVarLen(track, deltaOn);

        track.push_back(0x90u);
        track.push_back(static_cast<uint8_t>(note));
        track.push_back(100u);

        writeVarLen(track, 120u);

        track.push_back(0x80u);
        track.push_back(static_cast<uint8_t>(note));
        track.push_back(0u);
    }

    writeVarLen(track, 0u);

    track.push_back(0xFFu);
    track.push_back(0x2Fu);
    track.push_back(0x00u);

    std::vector<uint8_t> smf;

    smf.insert(smf.end(), { 'M', 'T', 'h', 'd' });

    writeBe32(smf, 6u);

    smf.push_back(0x00u);
    smf.push_back(0x00u);

    smf.push_back(0x00u);
    smf.push_back(0x01u);

    smf.push_back(0x01u);
    smf.push_back(0xE0u);

    smf.insert(smf.end(), { 'M', 'T', 'r', 'k' });

    writeBe32(
        smf,
        static_cast<uint32_t>(track.size()));

    smf.insert(
        smf.end(),
        track.begin(),
        track.end());

    return file.replaceWithData(
        smf.data(),
        smf.size());
}

// ============================================================
// VOICE SELECTION
// ============================================================

void SazarAudioProcessor::setBuiltInVoice(
    BuiltInVoiceId voiceId)
{
    builtInVoice = voiceId;

    switch (voiceId)
    {
        case BuiltInVoiceId::Qanun:
            currentSampleName = "Qanun (Built-In)";
            break;

        case BuiltInVoiceId::Oud:
            currentSampleName = "Oud (Built-In)";
            break;

        case BuiltInVoiceId::Kawala:
            currentSampleName = "Kawala (Built-In)";
            break;

        case BuiltInVoiceId::Saz:
            currentSampleName = "Saz (Built-In)";
            break;

        case BuiltInVoiceId::Baglama:
            currentSampleName = "Baglama (Built-In)";
            break;

        case BuiltInVoiceId::CustomSample:
            break;
    }
}

void SazarAudioProcessor::setRhythmStyle(
    RhythmStyleId style)
{
    rhythmStyle = style;

    rhythmPhaseSamples = 0.0;
    rhythmStep = 0;
}

// ============================================================
// SLIDE
// ============================================================

void SazarAudioProcessor::setSlidePitchSemitones(
    float semitones)
{
    const float clamped =
        std::clamp(semitones, -4.0f, 4.0f);

    slidePitchSemitones.store(clamped);

    if (auto* p = apvts.getParameter("slidePitch"))
    {
        p->setValueNotifyingHost(
            p->convertTo0to1(clamped));
    }
}

// ============================================================
// QUARTER TONES
// ============================================================

void SazarAudioProcessor::setQuarterToneOffset(
    int pitchClass0To11,
    float cents)
{
    if (pitchClass0To11 < 0 ||
        pitchClass0To11 >= 12)
    {
        return;
    }

    centsPerNote[
        static_cast<size_t>(pitchClass0To11)] =
        std::clamp(cents, -50.0f, 50.0f);

    if (pitchClass0To11 == 4)
    {
        if (auto* p = apvts.getParameter("quarterToneE"))
        {
            p->setValueNotifyingHost(
                p->convertTo0to1(centsPerNote[4]));
        }
    }
}

void SazarAudioProcessor::resetAllQuarterTones()
{
    currentScaleId = OrientalScaleId::Equal12;

    centsPerNote.fill(0.0f);

    if (auto* p = apvts.getParameter("quarterToneE"))
    {
        p->setValueNotifyingHost(
            p->convertTo0to1(0.0f));
    }
}

void SazarAudioProcessor::applyOrientalScale(
    OrientalScaleId scaleId)
{
    currentScaleId = scaleId;

    centsPerNote.fill(0.0f);

    switch (scaleId)
    {
        case OrientalScaleId::Equal12:
            break;

        case OrientalScaleId::Hijaz:
            centsPerNote[1] = -15.0f;
            centsPerNote[4] = -50.0f;
            centsPerNote[9] = -50.0f;
            break;

        case OrientalScaleId::Nahawand:
            centsPerNote[4] = -25.0f;
            centsPerNote[11] = -25.0f;
            break;

        case OrientalScaleId::Bayati:
            centsPerNote[2] = -50.0f;
            centsPerNote[9] = -50.0f;
            break;

        case OrientalScaleId::Kurd:
            centsPerNote[1] = -30.0f;
            centsPerNote[4] = -30.0f;
            break;

        case OrientalScaleId::Rast:
            centsPerNote[4] = -50.0f;
            centsPerNote[11] = -50.0f;
            break;
    }

    if (auto* p = apvts.getParameter("quarterToneE"))
    {
        p->setValueNotifyingHost(
            p->convertTo0to1(centsPerNote[4]));
    }
}

// ============================================================
// PANIC
// ============================================================

void SazarAudioProcessor::panicAllNotesOff()
{
    for (auto& v : voices)
    {
        v.active = false;
        v.releasing = false;
        v.env = 0.0;
        v.zoneSamples.reset();
    }

    for (auto& n : activeNoteCounts)
        n.store(0);

    heldLeftNotes.fill(false);

    activeChordRoot = -1;
    activeChordSize = 0;

    lastAccompBassNote = -1;
    lastAccompChordNotes.fill(-1);

    drumPlayGain = 0.0f;
}

// ============================================================
// PARAMETER SETTERS
// ============================================================

void SazarAudioProcessor::setGain(float newGain)
{
    if (auto* p = apvts.getParameter("gain"))
    {
        p->setValueNotifyingHost(
            p->convertTo0to1(
                std::clamp(newGain, 0.0f, 2.0f)));
    }
}

void SazarAudioProcessor::setPan(float newPan)
{
    if (auto* p = apvts.getParameter("pan"))
    {
        p->setValueNotifyingHost(
            p->convertTo0to1(
                std::clamp(newPan, -1.0f, 1.0f)));
    }
}

void SazarAudioProcessor::setDelayMix(float newMix)
{
    if (auto* p = apvts.getParameter("delayMix"))
    {
        p->setValueNotifyingHost(
            p->convertTo0to1(
                std::clamp(newMix, 0.0f, 1.0f)));
    }
}

void SazarAudioProcessor::setReverbMix(float newMix)
{
    if (auto* p = apvts.getParameter("reverbMix"))
    {
        p->setValueNotifyingHost(
            p->convertTo0to1(
                std::clamp(newMix, 0.0f, 1.0f)));
    }
}

void SazarAudioProcessor::setDistortionDrive(float newDrive)
{
    if (auto* p = apvts.getParameter("distortion"))
    {
        p->setValueNotifyingHost(
            p->convertTo0to1(
                std::clamp(newDrive, 0.0f, 1.0f)));
    }
}

void SazarAudioProcessor::setChorusMix(float newMix)
{
    if (auto* p = apvts.getParameter("chorusMix"))
    {
        p->setValueNotifyingHost(
            p->convertTo0to1(
                std::clamp(newMix, 0.0f, 1.0f)));
    }
}

// ============================================================
// UI NOTES
// ============================================================

void SazarAudioProcessor::triggerUiNoteOn(
    int midiNote,
    int velocity)
{
    if (midiNote < 0 || midiNote >= 128)
        return;

    if (autoAccompEnabled.load() &&
        midiNote < 60)
    {
        heldLeftNotes[
            static_cast<size_t>(midiNote)] = true;

        updateAccompanimentFromHeldNotes();
    }
    else
    {
        triggerNote(midiNote, velocity);
    }
}

void SazarAudioProcessor::triggerUiNoteOff(
    int midiNote)
{
    if (midiNote < 0 || midiNote >= 128)
        return;

    if (autoAccompEnabled.load() &&
        midiNote < 60)
    {
        heldLeftNotes[
            static_cast<size_t>(midiNote)] = false;

        updateAccompanimentFromHeldNotes();
    }
    else
    {
        releaseNote(midiNote);
    }
}

bool SazarAudioProcessor::isNoteLit(
    int midiNote) const noexcept
{
    if (midiNote < 0 || midiNote >= 128)
        return false;

    return activeNoteCounts[
        static_cast<size_t>(midiNote)].load() > 0;
}

// ============================================================
// EDITOR
// ============================================================

juce::AudioProcessorEditor*
SazarAudioProcessor::createEditor()
{
    return new SazarAudioProcessorEditor(*this);
}

bool SazarAudioProcessor::hasEditor() const
{
    return true;
}

// ============================================================
// PLUGIN INFORMATION
// ============================================================

const juce::String SazarAudioProcessor::getName() const
{
    return "SAZAR";
}

bool SazarAudioProcessor::acceptsMidi() const
{
    return true;
}

bool SazarAudioProcessor::producesMidi() const
{
    return false;
}

bool SazarAudioProcessor::isMidiEffect() const
{
    return false;
}

double SazarAudioProcessor::getTailLengthSeconds() const
{
    return 1.0;
}

int SazarAudioProcessor::getNumPrograms()
{
    return 1;
}

int SazarAudioProcessor::getCurrentProgram()
{
    return 0;
}

void SazarAudioProcessor::setCurrentProgram(int)
{
}

const juce::String
SazarAudioProcessor::getProgramName(int)
{
    return "Default";
}

void SazarAudioProcessor::changeProgramName(
    int,
    const juce::String&)
{
}

// ============================================================
// SAVE STATE
// ============================================================

void SazarAudioProcessor::getStateInformation(
    juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();

    state.setProperty(
        "scaleId",
        static_cast<int>(currentScaleId),
        nullptr);

    state.setProperty(
        "voiceId",
        static_cast<int>(builtInVoice),
        nullptr);

    state.setProperty(
        "rhythmStyle",
        static_cast<int>(rhythmStyle),
        nullptr);

    state.setProperty(
        "autoAccomp",
        autoAccompEnabled.load(),
        nullptr);

    std::unique_ptr<juce::XmlElement> xml(
        state.createXml());

    copyXmlToBinary(*xml, destData);
}

void SazarAudioProcessor::setStateInformation(
    const void* data,
    int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    std::unique_ptr<juce::XmlElement> xmlState(
        getXmlFromBinary(data, sizeInBytes));

    if (xmlState != nullptr &&
        xmlState->hasTagName(apvts.state.getType()))
    {
        auto vt = juce::ValueTree::fromXml(*xmlState);

        apvts.replaceState(vt);

        applyOrientalScale(
            static_cast<OrientalScaleId>(
                std::clamp<int>(
                    vt.getProperty("scaleId", 1),
                    0,
                    5)));

        setBuiltInVoice(
            static_cast<BuiltInVoiceId>(
                std::clamp<int>(
                    vt.getProperty("voiceId", 1),
                    0,
                    5)));

        setRhythmStyle(
            static_cast<RhythmStyleId>(
                std::clamp<int>(
                    vt.getProperty("rhythmStyle", 0),
                    0,
                    3)));

        autoAccompEnabled.store(
            static_cast<bool>(
                vt.getProperty("autoAccomp", false)));
    }
}

// ============================================================
// PLUGIN ENTRY POINT
// ============================================================

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SazarAudioProcessor();
}
