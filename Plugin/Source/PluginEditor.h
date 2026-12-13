#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include <memory>

class SazarAudioProcessorEditor : public juce::AudioProcessorEditor,
                                  private juce::Timer
{
public:
    explicit SazarAudioProcessorEditor(SazarAudioProcessor&);
    ~SazarAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    using SliderAttachment =
        juce::AudioProcessorValueTreeState::SliderAttachment;

    void timerCallback() override;
    void refreshSampleBrowserCombo();

    int hitTestKeyboard(juce::Point<float> pos) const;
    void updateSlideFromPoint(juce::Point<float> pos);

    void drawRoyalOrientalBackdrop(juce::Graphics& g);
    void drawPitchSlideOrb(juce::Graphics& g);
    void drawGoldenKeyboard(juce::Graphics& g);

    SazarAudioProcessor& audioProcessor;

    juce::TextButton loadAudioButton { "Load WAV / MP3" };
    juce::TextButton loadFolderButton { "Load Folder" };
    juce::TextButton loadDrumButton { "Load Drum WAV/MP3" };
    juce::TextButton importMidiButton { "Import MIDI" };
    juce::TextButton exportMidiButton { "Export MIDI" };
    juce::TextButton quarterToneEButton { "Quarter-Tone E (-50c)" };
    juce::TextButton resetTuningButton { "Reset Scale" };
    juce::TextButton panicButton { "Panic" };
    juce::TextButton accompToggleButton { "AT-3 Accomp: OFF" };

    juce::ComboBox voiceCombo;
    juce::ComboBox scaleCombo;
    juce::ComboBox rhythmCombo;
    juce::ComboBox sampleBrowserCombo;

    // SAZAR Keyboard Modes
    juce::ComboBox keyboardModeCombo;
    int keyboardMode = 0;

    juce::Slider gainSlider;
    juce::Slider panSlider;
    juce::Slider delaySlider;
    juce::Slider reverbSlider;
    juce::Slider distortionSlider;
    juce::Slider chorusSlider;

    std::unique_ptr<SliderAttachment> gainAttachment;
    std::unique_ptr<SliderAttachment> panAttachment;
    std::unique_ptr<SliderAttachment> delayAttachment;
    std::unique_ptr<SliderAttachment> reverbAttachment;
    std::unique_ptr<SliderAttachment> distortionAttachment;
    std::unique_ptr<SliderAttachment> chorusAttachment;

    std::shared_ptr<juce::FileChooser> activeFileChooser;

    juce::Rectangle<float> slideTrackBounds;
    juce::Rectangle<float> keyboardBounds;

    bool draggingSlideOrb = false;
    int pressedUiNote = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(
        SazarAudioProcessorEditor)
};
