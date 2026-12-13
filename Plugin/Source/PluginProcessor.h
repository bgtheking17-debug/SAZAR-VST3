#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Engine/SampleZoneEngine.h"
#include "KorgSetReader.h"
#include "KorgKsfReader.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>
#include <algorithm>
#include <cstddef>

class SazarAudioProcessor : public juce::AudioProcessor
{
public:

    enum class OrientalScaleId
    {
        Equal12 = 0,
        Hijaz = 1,
        Nahawand = 2,
        Bayati = 3,
        Kurd = 4,
        Rast = 5
    };

    enum class BuiltInVoiceId
    {
        CustomSample = 0,
        Qanun = 1,
        Oud = 2,
        Kawala = 3,
        Saz = 4,
        Baglama = 5
    };

    enum class RhythmStyleId
    {
        Off = 0,
        Maqsum = 1,
        Saidi = 2,
        Ayyub = 3
    };

    SazarAudioProcessor();
    ~SazarAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;

    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Audio loading

    bool loadAudioFile(const juce::File& file);

    bool loadKsfFile(
        const juce::File& file,
        int rootKey = 60,
        int lowKey = 0,
        int highKey = 127,
        bool looping = true
    );

    bool loadSampleZoneFile(
        const juce::File& file,
        int rootKey,
        int lowKey,
        int highKey,
        int lowVelocity,
        int highVelocity,
        bool looping,
        int loopStart,
        int loopEnd
    );

    bool loadDrumSampleFile(const juce::File& file);

    int scanAudioFolder(const juce::File& folder);

    int scanWavFolder(const juce::File& folder)
    {
        return scanAudioFolder(folder);
    }

    // KORG SET support

    bool scanKorgSetFolder(const juce::File& folder)
    {
        lastKorgSetScanResult =
            sazar::korg::KorgSetReader::Scan(folder);

        return lastKorgSetScanResult.success;
    }

    const sazar::korg::KorgSetScanResult&
    getLastKorgSetScanResult() const noexcept
    {
        return lastKorgSetScanResult;
    }

    int getKorgPcgCount() const noexcept
    {
        return lastKorgSetScanResult.pcgCount;
    }

    int getKorgPcmCount() const noexcept
    {
        return lastKorgSetScanResult.pcmCount;
    }

    int getKorgMultiSampleCount() const noexcept
    {
        return lastKorgSetScanResult.multiSampleCount;
    }

    int getKorgStyleCount() const noexcept
    {
        return lastKorgSetScanResult.styleCount;
    }

    int getKorgTotalFileCount() const noexcept
    {
        return lastKorgSetScanResult.totalFiles();
    }

    // MIDI

    bool importMidiFile(const juce::File& file);
    bool exportRhythmToMidiFile(const juce::File& file);

    const juce::Array<juce::File>& getScannedAudioFiles() const noexcept
    {
        return scannedAudioFiles;
    }

    const juce::Array<juce::File>& getScannedWavFiles() const noexcept
    {
        return scannedAudioFiles;
    }

    juce::String getCurrentSampleName() const
    {
        return currentSampleName;
    }

    juce::String getDrumSampleName() const
    {
        return drumSampleName;
    }

    bool hasLoadedSample() const noexcept
    {
        return !customSample.empty() || sampleZoneEngine.getNumZones() > 0;
    }

    void setBuiltInVoice(BuiltInVoiceId voiceId);

    BuiltInVoiceId getBuiltInVoice() const noexcept
    {
        return builtInVoice;
    }

    void setRhythmStyle(RhythmStyleId style);

    RhythmStyleId getRhythmStyle() const noexcept
    {
        return rhythmStyle;
    }

    void setSlidePitchSemitones(float semitones);

    float getSlidePitchSemitones() const noexcept
    {
        return slidePitchSemitones.load();
    }

    void setQuarterToneOffset(int pitchClass0To11, float cents);
    void resetAllQuarterTones();

    void applyOrientalScale(OrientalScaleId scaleId);

    OrientalScaleId getCurrentScaleId() const noexcept
    {
        return currentScaleId;
    }

    float getNoteClassCents(int pitchClass0To11) const noexcept;

    void setAutoAccompEnabled(bool enabled) noexcept
    {
        autoAccompEnabled.store(enabled);
    }

    bool isAutoAccompEnabled() const noexcept
    {
        return autoAccompEnabled.load();
    }

    void panicAllNotesOff();

    void setGain(float newGain);
    void setPan(float newPan);
    void setDelayMix(float newMix);
    void setReverbMix(float newMix);
    void setDistortionDrive(float newDrive);
    void setChorusMix(float newMix);

    void triggerUiNoteOn(int midiNote, int velocity = 110);
    void triggerUiNoteOff(int midiNote);

    bool isNoteLit(int midiNote) const noexcept;

    juce::AudioProcessorValueTreeState& getApvts() noexcept
    {
        return apvts;
    }

private:

    struct SynthVoice
    {
        bool active = false;
        bool releasing = false;

        int midiNote = 60;

        double phase = 0.0;
        double phase2 = 0.0;
        double samplePos = 0.0;

        double env = 0.0;
        float velocityGain = 0.25f;

        uint64_t age = 0;

        std::shared_ptr<std::vector<float>> zoneSamples;

        int zoneRootKey = 60;
        int zoneSampleRate = 44100;

        int zoneLoopStart = 0;
        int zoneLoopEnd = 0;

        bool zoneLooping = false;
    };

    struct MidiEventStep
    {
        double timeSec = 0.0;

        int midiNote = 60;
        int velocity = 100;

        double durationSec = 0.25;
        bool triggered = false;
        bool noteOffSent = false;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    double getSemitoneOffsetForNote(int midiNote) const noexcept;

    bool decodeAudioToMonoBuffer(
        const juce::File& file,
        std::vector<float>& outSamples,
        int& outRate
    );

    void triggerNote(int midiNote, int velocity);
    void releaseNote(int midiNote);

    void updateAccompanimentFromHeldNotes();
    void stepAt3Accompaniment(size_t numFrames);
    void stepRhythmAndDrum(size_t numFrames);
    void stepImportedMidi(size_t numFrames);

    void renderAudioAndEffects(
        size_t numFrames,
        float gain,
        float pan,
        float delayMix,
        float reverbMix,
        float drive,
        float chorusMix
    );

    juce::AudioProcessorValueTreeState apvts;

    std::atomic<float>* gainParam = nullptr;
    std::atomic<float>* panParam = nullptr;
    std::atomic<float>* delayMixParam = nullptr;
    std::atomic<float>* reverbMixParam = nullptr;

    std::atomic<float>* distortionParam = nullptr;
    std::atomic<float>* chorusMixParam = nullptr;

    std::atomic<float>* slidePitchParam = nullptr;
    std::atomic<float>* quarterToneEParam = nullptr;

    std::atomic<float> slidePitchSemitones { 0.0f };

    BuiltInVoiceId builtInVoice = BuiltInVoiceId::Qanun;

    RhythmStyleId rhythmStyle = RhythmStyleId::Off;
    OrientalScaleId currentScaleId = OrientalScaleId::Hijaz;

    std::array<float, 12> centsPerNote {};

    // Sample engine

    sazar::SampleZoneEngine sampleZoneEngine;

    std::vector<float> customSample;

    int customSampleRate = 44100;

    juce::String currentSampleName = "Qanun (Built-In)";

    juce::Array<juce::File> scannedAudioFiles;

    // KORG SET scan data

    sazar::korg::KorgSetScanResult lastKorgSetScanResult;

    // Drum engine

    std::vector<float> drumSamples;
    int drumSampleRate = 44100;

    double drumPlayPos = 0.0;

    float drumPlayGain = 0.0f;

    juce::String drumSampleName = "None";

    // Voices

    std::vector<SynthVoice> voices;

    std::vector<float> renderBufferStereo;

    // Effects

    std::vector<float> delayBufferL;
    std::vector<float> delayBufferR;

    size_t delayWriteIdx = 0;

    std::vector<float> chorusBufferL;
    std::vector<float> chorusBufferR;

    size_t chorusWriteIdx = 0;

    double chorusLfoPhase = 0.0;

    std::vector<float> combL;
    std::vector<float> combR;

    size_t combIdx = 0;

    // MIDI and accompaniment

    std::array<std::atomic<int>, 128> activeNoteCounts {};

    std::array<bool, 128> heldLeftNotes {};

    std::atomic<bool> autoAccompEnabled { false };

    int activeChordRoot = -1;

    std::array<int, 4> activeChordIntervals { 0, 3, 7, 12 };

    int activeChordSize = 0;

    int lastAccompBassNote = -1;

    std::array<int, 3> lastAccompChordNotes { -1, -1, -1 };

    double accompStepPhaseSamples = 0.0;

    int accompBeatStep = 0;

    double rhythmPhaseSamples = 0.0;

    int rhythmStep = 0;

    std::vector<MidiEventStep> importedMidiEvents;

    double importedMidiClockSec = 0.0;

    bool importedMidiPlaying = false;

    uint64_t noteAgeCounter = 0;

    double currentSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SazarAudioProcessor)
};
