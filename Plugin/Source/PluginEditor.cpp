#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr int kNumWhiteKeys = 17;

    const int kWhiteMidiNotes[kNumWhiteKeys] =
    {
        48, 50, 52, 53, 55, 57, 59,
        60, 62, 64, 65, 67, 69, 71, 72, 74, 76
    };

    bool isBlackSemitone(int note) noexcept
    {
        const int pc = note % 12;
        return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
    }
}

SazarAudioProcessorEditor::SazarAudioProcessorEditor(SazarAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    setSize(940, 620);
    setResizable(true, true);
    setResizeLimits(780, 540, 1400, 920);

    const auto goldFill = juce::Colour(0xff5a3707);
    const auto goldBright = juce::Colour(0xffffd166);
    const auto crimsonFill = juce::Colour(0xff6d1122);

    auto styleButton = [&](juce::TextButton& btn, juce::Colour fill, juce::Colour border)
    {
        btn.setColour(juce::TextButton::buttonColourId, fill);
        btn.setColour(juce::TextButton::buttonOnColourId, border);
        btn.setColour(juce::TextButton::textColourOffId, goldBright);
        btn.setColour(juce::TextButton::textColourOnId, juce::Colour(0xff140709));
        addAndMakeVisible(btn);
    };

    auto styleCombo = [&](juce::ComboBox& cb)
    {
        cb.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff230b10));
        cb.setColour(juce::ComboBox::textColourId, goldBright);
        cb.setColour(juce::ComboBox::outlineColourId, juce::Colour(0xffe5b84b));
        cb.setColour(juce::ComboBox::arrowColourId, goldBright);
        addAndMakeVisible(cb);
    };

    // AUDIO FILE BUTTON
    styleButton(loadAudioButton, goldFill, goldBright);

    loadAudioButton.onClick = [this]()
    {
        activeFileChooser = std::make_shared<juce::FileChooser>(
            "Select WAV or MP3 Sample",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            "*.wav;*.mp3");

        auto chooserPtr = activeFileChooser;

        chooserPtr->launchAsync(
            juce::FileBrowserComponent::openMode |
            juce::FileBrowserComponent::canSelectFiles,
            [this, chooserPtr](const juce::FileChooser& fc)
            {
                if (fc.getResult().existsAsFile() &&
                    audioProcessor.loadAudioFile(fc.getResult()))
                {
                    voiceCombo.setSelectedId(1, juce::dontSendNotification);
                    repaint();
                }

                activeFileChooser.reset();
            });
    };

    // FOLDER BUTTON
    styleButton(loadFolderButton, goldFill, goldBright);

    loadFolderButton.onClick = [this]()
    {
        activeFileChooser = std::make_shared<juce::FileChooser>(
            "Select WAV / MP3 Folder",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory));

        auto chooserPtr = activeFileChooser;

        chooserPtr->launchAsync(
            juce::FileBrowserComponent::openMode |
            juce::FileBrowserComponent::canSelectDirectories,
            [this, chooserPtr](const juce::FileChooser& fc)
            {
                if (fc.getResult().isDirectory())
                {
                    audioProcessor.scanAudioFolder(fc.getResult());
                    refreshSampleBrowserCombo();
                    repaint();
                }

                activeFileChooser.reset();
            });
    };

    // DRUM SAMPLE BUTTON
    styleButton(loadDrumButton, crimsonFill, goldBright);

    loadDrumButton.onClick = [this]()
    {
        activeFileChooser = std::make_shared<juce::FileChooser>(
            "Select Drum WAV or MP3",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            "*.wav;*.mp3");

        auto chooserPtr = activeFileChooser;

        chooserPtr->launchAsync(
            juce::FileBrowserComponent::openMode |
            juce::FileBrowserComponent::canSelectFiles,
            [this, chooserPtr](const juce::FileChooser& fc)
            {
                if (fc.getResult().existsAsFile() &&
                    audioProcessor.loadDrumSampleFile(fc.getResult()))
                {
                    rhythmCombo.setSelectedId(2, juce::dontSendNotification);
                    repaint();
                }

                activeFileChooser.reset();
            });
    };

    // MIDI IMPORT
    styleButton(importMidiButton, goldFill, goldBright);

    importMidiButton.onClick = [this]()
    {
        activeFileChooser = std::make_shared<juce::FileChooser>(
            "Import MIDI File",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            "*.mid;*.midi");

        auto chooserPtr = activeFileChooser;

        chooserPtr->launchAsync(
            juce::FileBrowserComponent::openMode |
            juce::FileBrowserComponent::canSelectFiles,
            [this, chooserPtr](const juce::FileChooser& fc)
            {
                if (fc.getResult().existsAsFile())
                {
                    audioProcessor.importMidiFile(fc.getResult());
                    repaint();
                }

                activeFileChooser.reset();
            });
    };

    // MIDI EXPORT
    styleButton(exportMidiButton, goldFill, goldBright);

    exportMidiButton.onClick = [this]()
    {
        activeFileChooser = std::make_shared<juce::FileChooser>(
            "Export Rhythm MIDI",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory)
                .getChildFile("SAZAR_Rhythm.mid"),
            "*.mid");

        auto chooserPtr = activeFileChooser;

        chooserPtr->launchAsync(
            juce::FileBrowserComponent::saveMode |
            juce::FileBrowserComponent::canSelectFiles,
            [this, chooserPtr](const juce::FileChooser& fc)
            {
                const auto target = fc.getResult();

                if (target.getFullPathName().isNotEmpty())
                    audioProcessor.exportRhythmToMidiFile(target);

                activeFileChooser.reset();
            });
    };

    // QUARTER TONE E
    styleButton(quarterToneEButton, crimsonFill, goldBright);

    quarterToneEButton.onClick = [this]()
    {
        const float cur = audioProcessor.getNoteClassCents(4);
        audioProcessor.setQuarterToneOffset(4, (cur < -10.0f) ? 0.0f : -50.0f);
        repaint();
    };

    // RESET TUNING
    styleButton(resetTuningButton, goldFill, goldBright);

    resetTuningButton.onClick = [this]()
    {
        audioProcessor.resetAllQuarterTones();
        scaleCombo.setSelectedId(1, juce::dontSendNotification);
        repaint();
    };

    // PANIC
    styleButton(panicButton, crimsonFill, juce::Colour(0xffff5964));

    panicButton.onClick = [this]()
    {
        audioProcessor.panicAllNotesOff();
        audioProcessor.setSlidePitchSemitones(0.0f);
        pressedUiNote = -1;
        repaint();
    };

    // ACCOMPANIMENT
    styleButton(accompToggleButton, goldFill, goldBright);
    accompToggleButton.setClickingTogglesState(true);

    accompToggleButton.setToggleState(
        audioProcessor.isAutoAccompEnabled(),
        juce::dontSendNotification);

    accompToggleButton.setButtonText(
        audioProcessor.isAutoAccompEnabled()
            ? "AT-3 Accomp: ON"
            : "AT-3 Accomp: OFF");

    accompToggleButton.onClick = [this, crimsonFill, goldFill]()
    {
        const bool on = accompToggleButton.getToggleState();

        audioProcessor.setAutoAccompEnabled(on);

        accompToggleButton.setButtonText(
            on ? "AT-3 Accomp: ON" : "AT-3 Accomp: OFF");

        accompToggleButton.setColour(
            juce::TextButton::buttonColourId,
            on ? crimsonFill : goldFill);

        repaint();
    };

    // VOICE SELECTOR
    voiceCombo.addItem("Loaded WAV / MP3", 1);
    voiceCombo.addItem("Qanun (קאנון)", 2);
    voiceCombo.addItem("Oud (עוד)", 3);
    voiceCombo.addItem("Kawala (קאוואלה)", 4);
    voiceCombo.addItem("Saz (סאז)", 5);
    voiceCombo.addItem("Baglama (בגלמה)", 6);

    voiceCombo.setSelectedId(
        static_cast<int>(audioProcessor.getBuiltInVoice()) + 1,
        juce::dontSendNotification);

    voiceCombo.onChange = [this]()
    {
        const int id = voiceCombo.getSelectedId();

        if (id >= 1 && id <= 6)
        {
            audioProcessor.setBuiltInVoice(
                static_cast<SazarAudioProcessor::BuiltInVoiceId>(id - 1));

            repaint();
        }
    };

    styleCombo(voiceCombo);

    // ORIENTAL SCALE SELECTOR
    scaleCombo.addItem("Equal 12", 1);
    scaleCombo.addItem("Hijaz (חיג'אז)", 2);
    scaleCombo.addItem("Nahawand (נהאוונד)", 3);
    scaleCombo.addItem("Bayati (ביאתי)", 4);
    scaleCombo.addItem("Kurd (כורד)", 5);
    scaleCombo.addItem("Rast (ראסת)", 6);

    scaleCombo.setSelectedId(
        static_cast<int>(audioProcessor.getCurrentScaleId()) + 1,
        juce::dontSendNotification);

    scaleCombo.onChange = [this]()
    {
        const int id = scaleCombo.getSelectedId();

        if (id >= 1 && id <= 6)
        {
            audioProcessor.applyOrientalScale(
                static_cast<SazarAudioProcessor::OrientalScaleId>(id - 1));

            repaint();
        }
    };

    styleCombo(scaleCombo);

    // RHYTHM SELECTOR
    rhythmCombo.addItem("Rhythm: OFF", 1);
    rhythmCombo.addItem("Maqsum (מקסום)", 2);
    rhythmCombo.addItem("Saidi (סעאידי)", 3);
    rhythmCombo.addItem("Ayyub (איווב)", 4);

    rhythmCombo.setSelectedId(
        static_cast<int>(audioProcessor.getRhythmStyle()) + 1,
        juce::dontSendNotification);

    rhythmCombo.onChange = [this]()
    {
        const int id = rhythmCombo.getSelectedId();

        if (id >= 1 && id <= 4)
        {
            audioProcessor.setRhythmStyle(
                static_cast<SazarAudioProcessor::RhythmStyleId>(id - 1));

            repaint();
        }
    };

    styleCombo(rhythmCombo);

    // SAMPLE BROWSER
    sampleBrowserCombo.setTextWhenNothingSelected(
        "Scanned WAV / MP3 Library (None)");

    sampleBrowserCombo.onChange = [this]()
    {
        const int idx = sampleBrowserCombo.getSelectedId() - 1;
        const auto& files = audioProcessor.getScannedAudioFiles();

        if (idx >= 0 && idx < files.size())
        {
            audioProcessor.loadAudioFile(files.getReference(idx));
            voiceCombo.setSelectedId(1, juce::dontSendNotification);
            repaint();
        }
    };

    styleCombo(sampleBrowserCombo);
    refreshSampleBrowserCombo();

    // KEYBOARD MODE SELECTOR
    keyboardModeCombo.addItem("CLASSIC", 1);
    keyboardModeCombo.addItem("ORIENTAL 2", 2);
    keyboardModeCombo.addItem("COLORFUL", 3);

    keyboardModeCombo.setSelectedId(1, juce::dontSendNotification);

    keyboardModeCombo.setColour(
        juce::ComboBox::backgroundColourId,
        juce::Colour(0xff16090b));

    keyboardModeCombo.setColour(
        juce::ComboBox::textColourId,
        goldBright);

    keyboardModeCombo.setColour(
        juce::ComboBox::outlineColourId,
        juce::Colour(0xffe5b84b));

    keyboardModeCombo.setColour(
        juce::ComboBox::arrowColourId,
        goldBright);

    addAndMakeVisible(keyboardModeCombo);

    keyboardModeCombo.onChange = [this]()
    {
        keyboardMode = keyboardModeCombo.getSelectedId() - 1;
        repaint();
    };

    // SLIDERS
    auto styleSlider = [&](juce::Slider& s)
    {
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

    // PARAMETER ATTACHMENTS
    auto& st = audioProcessor.getApvts();

    gainAttachment = std::make_unique<SliderAttachment>(st, "gain", gainSlider);
    panAttachment = std::make_unique<SliderAttachment>(st, "pan", panSlider);
    delayAttachment = std::make_unique<SliderAttachment>(st, "delayMix", delaySlider);
    reverbAttachment = std::make_unique<SliderAttachment>(st, "reverbMix", reverbSlider);
    distortionAttachment = std::make_unique<SliderAttachment>(st, "distortion", distortionSlider);
    chorusAttachment = std::make_unique<SliderAttachment>(st, "chorusMix", chorusSlider);

    startTimerHz(30);
}

void SazarAudioProcessorEditor::refreshSampleBrowserCombo()
{
    sampleBrowserCombo.clear(juce::dontSendNotification);

    const auto& files = audioProcessor.getScannedAudioFiles();

    for (int i = 0; i < files.size(); ++i)
    {
        sampleBrowserCombo.addItem(
            files.getReference(i).getFileNameWithoutExtension(),
            i + 1);
    }

    if (!files.isEmpty())
        sampleBrowserCombo.setSelectedId(1, juce::dontSendNotification);
}

void SazarAudioProcessorEditor::timerCallback()
{
    repaint();
}

void SazarAudioProcessorEditor::drawRoyalOrientalBackdrop(juce::Graphics& g)
{
    juce::ColourGradient grad(
        juce::Colour(0xff190509), 0.0f, 0.0f,
        juce::Colour(0xff0b0305), 0.0f,
        static_cast<float>(getHeight()), false);

    grad.addColour(0.5, juce::Colour(0xff2d0b12));

    g.setGradientFill(grad);
    g.fillRect(getLocalBounds());

    const auto outer = getLocalBounds().toFloat().reduced(8.0f);
    const auto inner = outer.reduced(6.0f);

    const auto gold = juce::Colour(0xffe5b84b);
    const auto crimson = juce::Colour(0xff9e1b2e);

    g.setColour(gold);
    g.drawRoundedRectangle(outer, 14.0f, 2.5f);

    g.setColour(gold.withAlpha(0.5f));
    g.drawRoundedRectangle(inner, 10.0f, 1.2f);

    g.setColour(crimson.withAlpha(0.8f));
    g.drawLine(
        24.0f, 54.0f,
        static_cast<float>(getWidth()) - 24.0f, 54.0f, 2.0f);

    g.setColour(gold.withAlpha(0.7f));
    g.drawLine(
        40.0f, 57.0f,
        static_cast<float>(getWidth()) - 40.0f, 57.0f, 1.0f);
}

// FIXED PITCH SLIDE ORB
void SazarAudioProcessorEditor::drawPitchSlideOrb(juce::Graphics& g)
{
    if (slideTrackBounds.isEmpty())
        return;

    g.setColour(juce::Colour(0xff1c080d));
    g.fillRoundedRectangle(slideTrackBounds, 8.0f);

    g.setColour(juce::Colour(0xffe5b84b));
    g.drawRoundedRectangle(slideTrackBounds, 8.0f, 1.5f);

    const float midX = slideTrackBounds.getCentreX();

    g.setColour(juce::Colour(0xffffd166).withAlpha(0.45f));
    g.drawLine(
        midX,
        slideTrackBounds.getY() + 6.0f,
        midX,
        slideTrackBounds.getBottom() - 6.0f,
        1.5f);

    const float norm =
        (std::clamp(audioProcessor.getSlidePitchSemitones(), -4.0f, 4.0f) + 4.0f) / 8.0f;

    const float orbR = 13.0f;
    const float minX = slideTrackBounds.getX() + orbR + 4.0f;
    const float maxX = slideTrackBounds.getRight() - orbR - 4.0f;
    const float orbX = minX + norm * (maxX - minX);
    const float orbY = slideTrackBounds.getCentreY();

    juce::ColourGradient orbGrad(
        juce::Colour(0xfffff0b3), orbX - 4.0f, orbY - 4.0f,
        juce::Colour(0xffb8142b), orbX + 6.0f, orbY + 6.0f, false);

    g.setGradientFill(orbGrad);
    g.fillEllipse(
        orbX - orbR,
        orbY - orbR,
        orbR * 2.0f,
        orbR * 2.0f);

    g.setColour(juce::Colour(0xffffd166));

    // JUCE FIX: drawEllipse expects Rectangle<float> and line thickness.
    g.drawEllipse(
        juce::Rectangle<float>(
            orbX - orbR,
            orbY - orbR,
            orbR * 2.0f,
            orbR * 2.0f),
        1.5f);
}

void SazarAudioProcessorEditor::drawGoldenKeyboard(juce::Graphics& g)
{
    if (keyboardBounds.isEmpty())
        return;

    const auto gold = juce::Colour(0xffe5b84b);

    g.setColour(juce::Colour(0xff140609));
    g.fillRoundedRectangle(keyboardBounds.expanded(4.0f), 8.0f);

    g.setColour(gold);
    g.drawRoundedRectangle(keyboardBounds.expanded(4.0f), 8.0f, 1.8f);

    const float whiteW =
        keyboardBounds.getWidth() / static_cast<float>(kNumWhiteKeys);

    const float whiteH = keyboardBounds.getHeight();

    // WHITE KEYS
    for (int i = 0; i < kNumWhiteKeys; ++i)
    {
        const int note = kWhiteMidiNotes[i];
        const bool lit = audioProcessor.isNoteLit(note);

        juce::Rectangle<float> kr(
            keyboardBounds.getX() + static_cast<float>(i) * whiteW,
            keyboardBounds.getY(),
            whiteW - 1.5f,
            whiteH);

        juce::Colour topCol;
        juce::Colour botCol;

        if (keyboardMode == 1)
        {
            topCol = lit ? juce::Colour(0xffff5265) : juce::Colour(0xff8f1829);
            botCol = lit ? juce::Colour(0xffd90028) : juce::Colour(0xff390812);
        }
        else if (keyboardMode == 2)
        {
            const juce::Colour colors[] =
            {
                juce::Colour(0xffff4055),
                juce::Colour(0xffffa52e),
                juce::Colour(0xffffff55),
                juce::Colour(0xff55ee9a),
                juce::Colour(0xff43caff),
                juce::Colour(0xff9d70ff),
                juce::Colour(0xffff66cc)
            };

            topCol = lit ? colors[i % 7] : juce::Colour(0xfffaf3e3);
            botCol = lit ? colors[i % 7].darker(0.45f) : juce::Colour(0xffe4cfa9);
        }
        else
        {
            topCol = lit ? juce::Colour(0xfffff0a6) : juce::Colour(0xfffaf3e3);
            botCol = lit ? juce::Colour(0xffd49b1a) : juce::Colour(0xffe4cfa9);
        }

        if (lit)
        {
            g.setColour(topCol.withAlpha(0.22f));
            g.fillRoundedRectangle(kr.expanded(5.0f), 7.0f);

            g.setColour(topCol.withAlpha(0.15f));
            g.fillRoundedRectangle(kr.expanded(9.0f), 9.0f);
        }

        juce::ColourGradient grad(
            topCol, kr.getX(), kr.getY(),
            botCol, kr.getX(), kr.getBottom(), false);

        g.setGradientFill(grad);
        g.fillRoundedRectangle(kr, 4.0f);

        g.setColour(lit ? topCol.brighter(0.4f) : juce::Colour(0xff4a2118));
        g.drawRoundedRectangle(kr, 4.0f, lit ? 2.5f : 1.0f);
    }

    // BLACK KEYS
    const float blackW = whiteW * 0.62f;
    const float blackH = whiteH * 0.62f;

    for (int i = 0; i < kNumWhiteKeys - 1; ++i)
    {
        const int note = kWhiteMidiNotes[i];
        const int nextNote = kWhiteMidiNotes[i + 1];

        if (nextNote - note == 2)
        {
            const int blackNote = note + 1;
            const bool lit = audioProcessor.isNoteLit(blackNote);

            const float xCenter =
                keyboardBounds.getX() + (static_cast<float>(i) + 1.0f) * whiteW;

            juce::Rectangle<float> br(
                xCenter - blackW * 0.5f,
                keyboardBounds.getY(),
                blackW,
                blackH);

            juce::Colour blackTop;
            juce::Colour blackBottom;

            if (keyboardMode == 1)
            {
                blackTop = lit ? juce::Colour(0xffff7180) : juce::Colour(0xff650d1b);
                blackBottom = lit ? juce::Colour(0xffd90028) : juce::Colour(0xff180308);
            }
            else if (keyboardMode == 2)
            {
                const juce::Colour colors[] =
                {
                    juce::Colour(0xffff4055),
                    juce::Colour(0xffffa52e),
                    juce::Colour(0xffffff55),
                    juce::Colour(0xff55ee9a),
                    juce::Colour(0xff43caff),
                    juce::Colour(0xff9d70ff),
                    juce::Colour(0xffff66cc)
                };

                blackTop = lit ? colors[i % 7] : juce::Colour(0xff270d12);
                blackBottom = lit ? colors[i % 7].darker(0.6f) : juce::Colour(0xff0b0305);
            }
            else
            {
                blackTop = lit ? juce::Colour(0xffffd166) : juce::Colour(0xff270d12);
                blackBottom = lit ? juce::Colour(0xffa86a00) : juce::Colour(0xff0b0305);
            }

            if (lit)
            {
                g.setColour(blackTop.withAlpha(0.3f));
                g.fillRoundedRectangle(br.expanded(5.0f), 5.0f);
            }

            juce::ColourGradient bGrad(
                blackTop, br.getX(), br.getY(),
                blackBottom, br.getX(), br.getBottom(), false);

            g.setGradientFill(bGrad);
            g.fillRoundedRectangle(br, 3.0f);

            g.setColour(
                lit ? blackTop.brighter(0.5f)
                    : juce::Colour(0xffd4af37).withAlpha(0.8f));

            g.drawRoundedRectangle(br, 3.0f, lit ? 2.2f : 1.0f);
        }
    }
}

int SazarAudioProcessorEditor::hitTestKeyboard(juce::Point<float> pos) const
{
    if (!keyboardBounds.contains(pos))
        return -1;

    const float whiteW =
        keyboardBounds.getWidth() / static_cast<float>(kNumWhiteKeys);

    const float blackW = whiteW * 0.62f;
    const float blackH = keyboardBounds.getHeight() * 0.62f;

    if (pos.y <= keyboardBounds.getY() + blackH)
    {
        for (int i = 0; i < kNumWhiteKeys - 1; ++i)
        {
            const int note = kWhiteMidiNotes[i];
            const int nextNote = kWhiteMidiNotes[i + 1];

            if (nextNote - note == 2)
            {
                const float xCenter =
                    keyboardBounds.getX() + (static_cast<float>(i) + 1.0f) * whiteW;

                juce::Rectangle<float> br(
                    xCenter - blackW * 0.5f,
                    keyboardBounds.getY(),
                    blackW,
                    blackH);

                if (br.contains(pos) && isBlackSemitone(note + 1))
                    return note + 1;
            }
        }
    }

    const int whiteIdx =
        static_cast<int>((pos.x - keyboardBounds.getX()) / whiteW);

    if (whiteIdx >= 0 && whiteIdx < kNumWhiteKeys)
        return kWhiteMidiNotes[whiteIdx];

    return -1;
}

void SazarAudioProcessorEditor::updateSlideFromPoint(juce::Point<float> pos)
{
    if (slideTrackBounds.isEmpty())
        return;

    const float orbR = 13.0f;
    const float minX = slideTrackBounds.getX() + orbR + 4.0f;
    const float maxX = slideTrackBounds.getRight() - orbR - 4.0f;

    const float norm = std::clamp(
        (pos.x - minX) / std::max(1.0f, maxX - minX),
        0.0f,
        1.0f);

    audioProcessor.setSlidePitchSemitones(norm * 8.0f - 4.0f);
}

void SazarAudioProcessorEditor::mouseDown(const juce::MouseEvent& e)
{
    if (slideTrackBounds.contains(e.position))
    {
        draggingSlideOrb = true;
        updateSlideFromPoint(e.position);
        repaint();
        return;
    }

    const int note = hitTestKeyboard(e.position);

    if (note >= 0)
    {
        pressedUiNote = note;
        audioProcessor.triggerUiNoteOn(note, 115);
        repaint();
    }
}

void SazarAudioProcessorEditor::mouseDrag(const juce::MouseEvent& e)
{
    if (draggingSlideOrb)
    {
        updateSlideFromPoint(e.position);
        repaint();
        return;
    }

    const int note = hitTestKeyboard(e.position);

    if (note != pressedUiNote)
    {
        if (pressedUiNote >= 0)
            audioProcessor.triggerUiNoteOff(pressedUiNote);

        pressedUiNote = note;

        if (pressedUiNote >= 0)
            audioProcessor.triggerUiNoteOn(pressedUiNote, 115);

        repaint();
    }
}

void SazarAudioProcessorEditor::mouseUp(const juce::MouseEvent&)
{
    if (draggingSlideOrb)
    {
        draggingSlideOrb = false;
        audioProcessor.setSlidePitchSemitones(0.0f);
        repaint();
        return;
    }

    if (pressedUiNote >= 0)
    {
        audioProcessor.triggerUiNoteOff(pressedUiNote);
        pressedUiNote = -1;
        repaint();
    }
}

void SazarAudioProcessorEditor::paint(juce::Graphics& g)
{
    drawRoyalOrientalBackdrop(g);

    g.setColour(juce::Colour(0xffffdf85));
    g.setFont(juce::FontOptions(24.0f, juce::Font::bold));

    g.drawText(
        "SAZAR PRO — ORIENTAL ENGINE",
        0, 14, getWidth(), 32,
        juce::Justification::centred);

    g.setColour(juce::Colour(0xfff5d78e));
    g.setFont(juce::FontOptions(13.0f, juce::Font::bold));

    g.drawText(
        "Voice: " + audioProcessor.getCurrentSampleName() +
        "   |   Drum: " + audioProcessor.getDrumSampleName(),
        26, 108, 560, 20,
        juce::Justification::centredLeft);

    g.setColour(juce::Colour(0xffff8fa3));

    g.drawText(
        "Slide Pitch: " +
        juce::String(audioProcessor.getSlidePitchSemitones(), 2) + " st",
        600, 108, 314, 20,
        juce::Justification::centredRight);

    g.setColour(juce::Colour(0xffffdf85));
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));

    g.drawText("GAIN", gainSlider.getX(), gainSlider.getY() - 18,
        gainSlider.getWidth(), 16, juce::Justification::centred);

    g.drawText("PAN", panSlider.getX(), panSlider.getY() - 18,
        panSlider.getWidth(), 16, juce::Justification::centred);

    g.drawText("DELAY", delaySlider.getX(), delaySlider.getY() - 18,
        delaySlider.getWidth(), 16, juce::Justification::centred);

    g.drawText("REVERB", reverbSlider.getX(), reverbSlider.getY() - 18,
        reverbSlider.getWidth(), 16, juce::Justification::centred);

    g.drawText("DISTORTION", distortionSlider.getX(), distortionSlider.getY() - 18,
        distortionSlider.getWidth(), 16, juce::Justification::centred);

    g.drawText("CHORUS", chorusSlider.getX(), chorusSlider.getY() - 18,
        chorusSlider.getWidth(), 16, juce::Justification::centred);

    g.setColour(juce::Colour(0xffffdf85));

    g.drawText(
        "SLIDE PITCH ORB (-4 to +4 st)",
        static_cast<int>(slideTrackBounds.getX()),
        static_cast<int>(slideTrackBounds.getY()) - 18,
        static_cast<int>(slideTrackBounds.getWidth()),
        16,
        juce::Justification::centred);

    drawPitchSlideOrb(g);
    drawGoldenKeyboard(g);
}

void SazarAudioProcessorEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();
    const int margin = 24;
    const int innerW = w - margin * 2;

    loadAudioButton.setBounds(margin, 66, 130, 32);
    loadFolderButton.setBounds(margin + 138, 66, 110, 32);
    loadDrumButton.setBounds(margin + 256, 66, 155, 32);
    importMidiButton.setBounds(margin + 419, 66, 105, 32);
    exportMidiButton.setBounds(margin + 532, 66, 105, 32);
    quarterToneEButton.setBounds(margin + 645, 66, 145, 32);
    resetTuningButton.setBounds(w - margin - 135, 66, 75, 32);
    panicButton.setBounds(w - margin - 54, 66, 54, 32);

    const int row2W = (innerW - 24) / 4;

    voiceCombo.setBounds(margin, 134, row2W, 28);
    scaleCombo.setBounds(margin + row2W + 8, 134, row2W, 28);
    rhythmCombo.setBounds(margin + (row2W + 8) * 2, 134, row2W, 28);
    accompToggleButton.setBounds(margin + (row2W + 8) * 3, 134, row2W, 28);

    sampleBrowserCombo.setBounds(margin, 170, innerW - 190, 26);
    keyboardModeCombo.setBounds(margin + innerW - 180, 170, 180, 26);

    const int fxW = (innerW - 50) / 6;
    const int fxY = 228;

    gainSlider.setBounds(margin, fxY, fxW, 68);
    panSlider.setBounds(margin + (fxW + 10) * 1, fxY, fxW, 68);
    delaySlider.setBounds(margin + (fxW + 10) * 2, fxY, fxW, 68);
    reverbSlider.setBounds(margin + (fxW + 10) * 3, fxY, fxW, 68);
    distortionSlider.setBounds(margin + (fxW + 10) * 4, fxY, fxW, 68);
    chorusSlider.setBounds(margin + (fxW + 10) * 5, fxY, fxW, 68);

    slideTrackBounds = juce::Rectangle<float>(
        static_cast<float>(margin),
        330.0f,
        static_cast<float>(innerW),
        38.0f);

    const float kbTop = 384.0f;

    const float kbH = std::max(
        120.0f,
        static_cast<float>(h) - kbTop - 22.0f);

    keyboardBounds = juce::Rectangle<float>(
        static_cast<float>(margin),
        kbTop,
        static_cast<float>(innerW),
        kbH);
}
