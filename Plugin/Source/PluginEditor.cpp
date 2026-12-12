#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr int kNumWhiteKeys = 17;
const int kWhiteMidiNotes[kNumWhiteKeys] = {
    48, 50, 52, 53, 55, 57, 59,
    60, 62, 64, 65, 67, 69, 71, 72, 74, 76
};

bool isBlackSemitone(int note) noexcept {
    const int pc = note % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}
} // namespace

SazarAudioProcessorEditor::SazarAudioProcessorEditor(SazarAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p) {
    setSize(940, 620);
    setResizable(true, true);
    setResizeLimits(780, 540, 1400, 920);

    const auto goldFill = juce::Colour(0xff5a3707);
    const auto goldBright = juce::Colour(0xffffd166);
    const auto crimsonFill = juce::Colour(0xff6d1122);

    auto styleButton = [&](juce::TextButton& btn, juce::Colour fill, juce::Colour border) {
        btn.setColour(juce::TextButton::buttonColourId, fill);
        btn.setColour(juce::TextButton::buttonOnColourId, border);
        btn.setColour(juce::TextButton::textColourOffId, goldBright);
        btn.setColour(juce::TextButton::textColourOnId, juce::Colour(0xff140709));
        addAndMakeVisible(btn);
    };

    auto styleCombo = [&](juce::ComboBox& cb) {
        cb.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff230b10));
        cb.setColour(juce::ComboBox::textColourId, goldBright);
        cb.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xffe5b84b));
        cb.setColour(juce::ComboBox::arrowColourId, goldBright);
        addAndMakeVisible(cb);
    };

    styleButton(loadAudioButton, goldFill, goldBright);
    loadAudioButton.onClick = [this]() {
        activeFileChooser = std::make_shared<juce::FileChooser>(
            "Select WAV or MP3 Sample",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            "*.wav;*.mp3");
        auto chooserPtr = activeFileChooser;
        chooserPtr->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, chooserPtr](const juce::FileChooser& fc) {
                if (fc.getResult().existsAsFile() && audioProcessor.loadAudioFile(fc.getResult())) {
                    voiceCombo.setSelectedId(1, juce::dontSendNotification);
                    repaint();
                }
                activeFileChooser.reset();
            });
    };

    styleButton(loadFolderButton, goldFill, goldBright);
    loadFolderButton.onClick = [this]() {
        activeFileChooser = std::make_shared<juce::FileChooser>(
            "Select WAV / MP3 Folder",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory));
        auto chooserPtr = activeFileChooser;
        chooserPtr->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [this, chooserPtr](const juce::FileChooser& fc) {
                if (fc.getResult().isDirectory()) {
                    audioProcessor.scanAudioFolder(fc.getResult());
                    refreshSampleBrowserCombo();
                    repaint();
                }
                activeFileChooser.reset();
            });
    };

    styleButton(loadDrumButton, crimsonFill, goldBright);
    loadDrumButton.onClick = [this]() {
        activeFileChooser = std::make_shared<juce::FileChooser>(
            "Select Drum WAV or MP3",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            "*.wav;*.mp3");
        auto chooserPtr = activeFileChooser;
        chooserPtr->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, chooserPtr](const juce::FileChooser& fc) {
                if (fc.getResult().existsAsFile() && audioProcessor.loadDrumSampleFile(fc.getResult())) {
                    rhythmCombo.setSelectedId(2, juce::dontSendNotification);
                    repaint();
                }
                activeFileChooser.reset();
            });
    };

    styleButton(importMidiButton, goldFill, goldBright);
    importMidiButton.onClick = [this]() {
        activeFileChooser = std::make_shared<juce::FileChooser>(
            "Import MIDI File",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            "*.mid;*.midi");
        auto chooserPtr = activeFileChooser;
        chooserPtr->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, chooserPtr](const juce::FileChooser& fc) {
                if (fc.getResult().existsAsFile()) {
                    audioProcessor.importMidiFile(fc.getResult());
                    repaint();
                }
                activeFileChooser.reset();
            });
    };

    styleButton(exportMidiButton, goldFill, goldBright);
    exportMidiButton.onClick = [this]() {
        activeFileChooser = std::make_shared<juce::FileChooser>(
            "Export Rhythm MIDI",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("SAZAR_Rhythm.mid"),
            "*.mid");
        auto chooserPtr = activeFileChooser;
        chooserPtr->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [this, chooserPtr](const juce::FileChooser& fc) {
                const auto target = fc.getResult();
                if (target.getFullPathName().isNotEmpty()) {
                    audioProcessor.exportRhythmToMidiFile(target);
                }
                activeFileChooser.reset();
            });
    };

    styleButton(quarterToneEButton, crimsonFill, goldBright);
    quarterToneEButton.onClick = [this]() {
        const float cur = audioProcessor.getNoteClassCents(4);
        audioProcessor.setQuarterToneOffset(4, (cur < -10.0f) ? 0.0f : -50.0f);
        repaint();
    };

    styleButton(resetTuningButton, goldFill, goldBright);
    resetTuningButton.onClick = [this]() {
        audioProcessor.resetAllQuarterTones();
        scaleCombo.setSelectedId(1, juce::dontSendNotification);
        repaint();
    };

    styleButton(panicButton, crimsonFill, juce::Colour(0xffff5964));
    panicButton.onClick = [this]() {
        audioProcessor.panicAllNotesOff();
        audioProcessor.setSlidePitchSemitones(0.0f);
        pressedUiNote = -1;
        repaint();
    };

    styleButton(accompToggleButton, goldFill, goldBright);
    accompToggleButton.setClickingTogglesState(true);
    accompToggleButton.setToggleState(audioProcessor.isAutoAccompEnabled(), juce::dontSendNotification);
    accompToggleButton.setButtonText(audioProcessor.isAutoAccompEnabled() ? "AT-3 Accomp: ON" : "AT-3 Accomp: OFF");
    accompToggleButton.onClick = [this, crimsonFill, goldFill]() {
        const bool on = accompToggleButton.getToggleState();
        audioProcessor.setAutoAccompEnabled(on);
        accompToggleButton.setButtonText(on ? "AT-3 Accomp: ON" : "AT-3 Accomp: OFF");
        accompToggleButton.setColour(juce::TextButton::buttonColourId, on ? crimsonFill : goldFill);
        repaint();
    };

    voiceCombo.addItem("Loaded WAV / MP3", 1);
    voiceCombo.addItem("Qanun (קאנון)", 2);
    voiceCombo.addItem("Oud (עוד)", 3);
    voiceCombo.addItem("Kawala (קאוואלה)", 4);
    voiceCombo.addItem("Saz (סאז)", 5);
    voiceCombo.addItem("Baglama (בגלמה)", 6);
    voiceCombo.setSelectedId(static_cast<int>(audioProcessor.getBuiltInVoice()) + 1, juce::dontSendNotification);
    voiceCombo.onChange = [this]() {
        const int id = voiceCombo.getSelectedId();
        if (id >= 1 && id <= 6) {
            audioProcessor.setBuiltInVoice(static_cast<SazarAudioProcessor::BuiltInVoiceId>(id - 1));
            repaint();
        }
    };
    styleCombo(voiceCombo);

    scaleCombo.addItem("Equal 12", 1);
    scaleCombo.addItem("Hijaz (חיג'אז)", 2);
    scaleCombo.addItem("Nahawand (נהאוונד)", 3);
    scaleCombo.addItem("Bayati (ביאתי)", 4);
    scaleCombo.addItem("Kurd (כורד)", 5);
    scaleCombo.addItem("Rast (ראסת)", 6);
    scaleCombo.setSelectedId(static_cast<int>(audioProcessor.getCurrentScaleId()) + 1, juce::dontSendNotification);
    scaleCombo.onChange = [this]() {
        const int id = scaleCombo.getSelectedId();
        if (id >= 1 && id <= 6) {
            audioProcessor.applyOrientalScale(static_cast<SazarAudioProcessor::OrientalScaleId>(id - 1));
            repaint();
        }
    };
    styleCombo(scaleCombo);

    rhythmCombo.addItem("Rhythm: OFF", 1);
    rhythmCombo.addItem("Maqsum (מקסום)", 2);
    rhythmCombo.addItem("Saidi (סעאידי)", 3);
    rhythmCombo.addItem("Ayyub (איווב)", 4);
    rhythmCombo.setSelectedId(static_cast<int>(audioProcessor.getRhythmStyle()) + 1, juce::dontSendNotification);
    rhythmCombo.onChange = [this]() {
        const int id = rhythmCombo.getSelectedId();
        if (id >= 1 && id <= 4) {
            audioProcessor.setRhythmStyle(static_cast<SazarAudioProcessor::RhythmStyleId>(id - 1));
            repaint();
        }
    };
    styleCombo(rhythmCombo);

    sampleBrowserCombo.setTextWhenNothingSelected("Scanned WAV / MP3 Library (None)");
    sampleBrowserCombo.onChange = [this]() {
        const int idx = sampleBrowserCombo.getSelectedId() - 1;
        const auto& files = audioProcessor.getScannedAudioFiles();
        if (idx >= 0 && idx < files.size()) {
            audioProcessor.loadAudioFile(files.getReference(idx));
            voiceCombo.setSelectedId(1, juce::dontSendNotification);
            repaint();
        }
    };
    styleCombo(sampleBrowserCombo);
    refreshSampleBrowserCombo();

    auto styleSlider = [&](juce::Slider& s) {
        s.setSliderStyle(juce::Slider::LinearHorizontal);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 18);
        s.setColour(juce::Slider::thumbColourId, goldBright);
        s.setColour(juce::Slider::trackColourId, juce::Colour(0xff9e1b2e));
        s.setColour(juce::Slider::backgroundColourId, juce::Colour(0xff230b10));
        s.setColour(juce::Slider::textBoxTextColourId, goldBright);
        s.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0xff19070b));
        s.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0xffd4af37));
        addAndMakeVisible(s);
    };

    styleSlider(gainSlider);
    styleSlider(panSlider);
    styleSlider(delaySlider);
    styleSlider(reverbSlider);
    styleSlider(distortionSlider);
    styleSlider(chorusSlider);

    auto& st = audioProcessor.getApvts();
    gainAttachment = std::make_unique<SliderAttachment>(st, "gain", gainSlider);
    panAttachment = std::make_unique<SliderAttachment>(st, "pan", panSlider);
    delayAttachment = std::make_unique<SliderAttachment>(st, "delayMix", delaySlider);
    reverbAttachment = std::make_unique<SliderAttachment>(st, "reverbMix", reverbSlider);
