#include "PluginEditor.h"
#include "Core/TransientDetector.h"

namespace
{
    constexpr int numPads = 16;
    const juce::Colour panel { 0xff1c1f26 }, accent { 0xffff8a3d };

    juce::String describePitch (const neuro::PitchEstimate& p)
    {
        using Status = neuro::PitchEstimate::Status;

        if (p.status == Status::tooShort)  return "too short to analyse";
        if (p.status == Status::unpitched) return "unpitched";

        const auto cents = juce::roundToInt (p.cents());
        auto text = juce::MidiMessage::getMidiNoteName (p.nearestNote(), true, true, 3) + (cents >= 0 ? " +" : " ")
                    + juce::String (cents) + " c (" + juce::String (p.frequency, 1) + " Hz)  "
                    + juce::String (juce::roundToInt (p.confidence * 100.0f)) + "%";

        return p.status == Status::uncertain ? "uncertain: " + text + (p.ambiguous ? ", likely polyphonic" : "") : text;
    }

    juce::String describeKey (const neuro::KeyEstimate& k)
    {
        auto name = [] (const neuro::KeyEstimate::Candidate& c)
        {
            return juce::String (neuro::pitchClassName (c.tonic)) + (c.minor ? " minor" : " major");
        };

        if (k.status == neuro::KeyEstimate::Status::unavailable)
            return "unavailable";

        const auto best = name (k.candidates[0]) + " (r " + juce::String (k.candidates[0].correlation, 2) + ")";
        return k.status == neuro::KeyEstimate::Status::key ? best + ", alt " + name (k.candidates[1])
                                                         : "uncertain: " + best + " / " + name (k.candidates[1]);
    }

    std::unique_ptr<juce::Label> setupKnob (juce::Slider& s, juce::Component& parent, const juce::String& name)
    {
        s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
        parent.addAndMakeVisible (s);

        auto label = std::make_unique<juce::Label> (name, name);
        label->setFont (juce::FontOptions (11.0f));
        label->setJustificationType (juce::Justification::centred);
        label->attachToComponent (&s, false);
        return label;
    }
}

void NeuroMPCEditor::Pad::paint (juce::Graphics& g)
{
    auto& processor = editor.proc;
    const auto p = padIndex();
    const auto& def = processor.getPads()[p];
    const auto keys = processor.isKeyboardMode();
    const auto sliceIndex = def.sliceId > 0 ? processor.getSlices().indexOfId (def.sliceId) : -1;
    const auto assigned = processor.getSample() != nullptr && (keys || sliceIndex >= 0);
    auto r = getLocalBounds().toFloat().reduced (3.0f);

    const auto& theme = neuro::ui::themeOf (*this);
    const auto drumTint = juce::Colour (def.colour);
    const auto hasKitColour = assigned && def.colour != neuro::PadDefinition {}.colour;

    // Underlit pad: light from below in its own colour; a hit floods it and spills around the edge.
    if (lit)
    {
        neuro::ui::NeuroLookAndFeel::glowAround (g, r, theme.radius, theme.accent, 1.0f);
        g.setColour (theme.accent);
        g.fillRoundedRectangle (r, theme.radius);
    }
    else if (hasKitColour)
    {
        g.setGradientFill (juce::ColourGradient::vertical (drumTint.darker (0.35f), r.getY(), drumTint.brighter (0.25f), r.getBottom()));
        g.fillRoundedRectangle (r, theme.radius);
    }
    else
    {
        neuro::ui::NeuroLookAndFeel::fillFace (g, r, theme, assigned ? 0.5f : 0.12f);
        neuro::ui::NeuroLookAndFeel::glowAround (g, r, theme.radius, theme.metal ? theme.onText : theme.accent, assigned ? 0.55f : 0.2f, 2);
    }

    if (p == editor.selectedPad)
    {
        g.setColour (theme.hairline ? theme.glow : theme.metal ? theme.onText : theme.glow);
        g.drawRoundedRectangle (r, theme.radius, 2.0f);
    }

    const auto chordPad = ! keys && (int) processor.apvts.getRawParameterValue (ParamIDs::chords)->load() == 2;
    const auto label = chordPad ? juce::String (processor.getPadChord (p % neuro::padsPerBank).name())
                     : keys ? juce::String ("KEY")
                     : ! def.name.empty() ? juce::String (def.name)
                     : sliceIndex >= 0 ? "S" + juce::String (sliceIndex + 1) : juce::String ("empty");

    g.setColour (lit ? theme.onText : hasKitColour ? juce::Colours::white : theme.text.withAlpha (assigned ? 0.9f : 0.4f));
    g.setFont (11.0f);
    g.drawFittedText (juce::String::charToString ((juce::juce_wchar) ('A' + p / neuro::padsPerBank)) + juce::String (p % neuro::padsPerBank + 1)
                          + "\n" + label + "\n" + juce::MidiMessage::getMidiNoteName (processor.padNote (p), true, true, 3),
                      r.toNearestInt(), juce::Justification::centred, 3);
}

void NeuroMPCEditor::Pad::mouseDown (const juce::MouseEvent& e)
{
    auto velocity = 1.0f - 0.7f * (float) e.y / (float) juce::jmax (1, getHeight());
    heldNote = editor.proc.padNote (padIndex());
    editor.proc.auditionNote (heldNote, velocity);
    editor.selectPad (padIndex());
}

void NeuroMPCEditor::Pad::mouseUp (const juce::MouseEvent&)
{
    if (heldNote >= 0)
        editor.proc.auditionNote (heldNote, 0.0f);

    heldNote = -1;
}

NeuroMPCEditor::NeuroMPCEditor (NeuroMPCProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &savePresetButton, &relinkButton, &waveform, &loadButton, &autoButton, &gridButton,
                                                             &clearButton, &sensitivity, &gridDivisions, &playMode, &info,
                                                             &sliceTitle, &durationInfo, &targetSeconds, &stretch,
                                                             &halfButton, &doubleButton, &resetButton, &allButton,
                                                             &preserveTransients, &pitchInfo, &rootNote,
                                                             &octaveDown, &octaveUp, &semitoneInfo, &fineCents, &pitchMode,
                                                             &keyMode, &scale, &scaleRoot, &lfoShape, &lfoSync, &playKey, &keyMenu, &libraryButton, &tempoLock })
        addAndMakeVisible (c);

    attachButton (tempoLock, ParamIDs::tempoLock);
    addAndMakeVisible (sampleBpm);
    sampleBpm.setComponentID ("nomap"); // a typed value, not a performance control
    sampleBpm.setEditable (false, true, false); // double-click to type
    sampleBpm.setJustificationType (juce::Justification::centred);
    sampleBpm.setColour (juce::Label::outlineColourId, juce::Colours::white.withAlpha (0.25f));
    sampleBpm.onEditorShow = [this]
    {
        if (auto* ed = sampleBpm.getCurrentTextEditor())
            ed->setText (proc.getSampleTempo() > 0.0 ? juce::String (proc.getSampleTempo(), 2) : juce::String(), false);
    };
    sampleBpm.onTextChange = [this]
    {
        proc.setSampleTempo (sampleBpm.getText().retainCharacters ("0123456789.").getDoubleValue());
        updateSampleBpm();
    };
    updateSampleBpm();
    tempoLock.setTooltip ("Tempo lock (on by default): the sample's length follows the song tempo, and the Transpose knob "
                          "re-pitches it without changing speed. Off: the sample plays at its original speed and Transpose "
                          "changes the speed with the pitch (varispeed).");

    // Sample library: a browser over the waveform (your folders, by type / pack / BPM / key; preview; kit builder).
    addChildComponent (libraryPanel);
    libraryPanel.setComponentID ("nomap"); // a file browser, not a performance control (the Library button is mappable)
    libraryButton.setClickingTogglesState (true);
    libraryButton.setTooltip ("Sample library: browse your sample folders, preview, load, or build a kit on the pads");
    libraryButton.onClick = [this]
    {
        libraryPanel.setVisible (libraryButton.getToggleState());
        if (libraryPanel.isVisible()) libraryPanel.toFront (true);
    };
    libraryPanel.onClose = [this] { libraryButton.setToggleState (false, juce::dontSendNotification); };
    libraryPanel.onLoaded = [this] { updateChopPanel(); };

    for (int pc = 0; pc < 12; ++pc)
    {
        auto& b = noteButtons[(size_t) pc];
        b.setButtonText (neuro::pitchClassName (pc));
        b.setClickingTogglesState (false);
        b.setColour (juce::TextButton::buttonOnColourId, accent);
        b.setTooltip ("Shift the slice so its root lands on " + juce::String (neuro::pitchClassName (pc)));
        b.onClick = [this, pc]
        {
            const auto sel = waveform.getSelectedSlice();

            if (sel >= 0 && sel < proc.getSlices().size())
                setSelectedPitch (neuro::shiftForPitchClass (selectedRoot(), proc.getSlices().getSlices()[(size_t) sel].pitchSemitones, pc));
        };
        addAndMakeVisible (b);
    }

    auto currentPitch = [this]
    {
        const auto sel = waveform.getSelectedSlice();
        return sel >= 0 && sel < proc.getSlices().size() ? proc.getSlices().getSlices()[(size_t) sel].pitchSemitones : 0.0f;
    };

    octaveDown.onClick = [this, currentPitch] { setSelectedPitch (currentPitch() - 12.0f); };
    octaveUp.onClick   = [this, currentPitch] { setSelectedPitch (currentPitch() + 12.0f); };
    fineCents.setRange (-100.0, 100.0, 1.0);
    fineCents.setTextValueSuffix (" c");
    fineCents.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
    fineCents.onValueChange = [this, currentPitch]
    {
        setSelectedPitch (std::round (currentPitch()) + (float) fineCents.getValue() / 100.0f);
    };
    pitchMode.addItemList ({ "Resample", "Keep length" }, 1);
    pitchMode.setTooltip ("Resample: classic sampler (pitch changes duration). Keep length: rendered pitch-shift");
    pitchMode.onChange = [this]
    {
        const auto sel = waveform.getSelectedSlice();

        if (sel >= 0 && sel < proc.getSlices().size())
            proc.editSlices ([sel, mode = pitchMode.getSelectedId() == 2 ? neuro::PitchMode::keepLength : neuro::PitchMode::resample] (auto& set)
                             { set.setPitchMode (sel, mode); });
    };

    for (int i = 0; i < numPads; ++i)
        addAndMakeVisible (*pads.emplace_back (std::make_unique<Pad> (*this, i)));

    for (int b = 0; b < neuro::numBanks; ++b)
    {
        auto& button = bankButtons[(size_t) b];
        button.setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + b)));
        button.setRadioGroupId (1);
        button.setClickingTogglesState (true);
        button.setColour (juce::TextButton::buttonOnColourId, accent);
        button.onClick = [this, b]
        {
            auto* bankParam = proc.apvts.getParameter (ParamIDs::padBank);
            bankParam->setValueNotifyingHost (bankParam->convertTo0to1 ((float) b)); // hardware pads follow (see processBlock)
            currentBank = b;
            selectPad (b * neuro::padsPerBank + selectedPad % neuro::padsPerBank);
        };
        addAndMakeVisible (button);
    }

    bankButtons[0].setToggleState (true, juce::dontSendNotification);

    // Note Repeat, always at hand next to the banks: hold REPEAT and play pads (or map it to a controller button).
    repeatHold.setComponentID (juce::String ("param:") + ParamIDs::noteRepeat);
    repeatHold.setColour (juce::TextButton::buttonOnColourId, accent);
    repeatHold.setTooltip ("Hold, then play pads: they repeat at the rate (1 bar .. 1/128). Gate, swing and latch: CHOP tab. "
                           "MIDI Learn it to a controller button for a hardware Note Repeat");
    repeatHold.onStateChange = [this]
    {
        if (const auto down = repeatHold.isDown(); down != repeatHeldDown)
        {
            repeatHeldDown = down;
            if (! repeatLock.getToggleState())
                setRepeat (down);
        }
    };
    repeatLock.setTooltip ("Keep Note Repeat on without holding REPEAT");
    repeatLock.onClick = [this] { setRepeat (repeatLock.getToggleState()); };
    for (auto* n : neuro::repeatRateNames) repeatRate.addItem (n, repeatRate.getNumItems() + 1);
    attachCombo (repeatRate, ParamIDs::repeatRate);
    repeatRate.setTooltip ("Note Repeat rate: 1 bar .. 1/128 (T = triplet)");
    for (auto* c : { (juce::Component*) &repeatHold, (juce::Component*) &repeatLock, (juce::Component*) &repeatRate })
        addAndMakeVisible (c);

    for (auto* tab : { &sliceTab, &padTab, &arpTab, &genTab, &seqTab, &evolveTab, &kitTab, &chopTab, &chordTab })
    {
        tab->setRadioGroupId (2);
        tab->setClickingTogglesState (true);
        tab->setColour (juce::TextButton::buttonOnColourId, accent.darker (0.3f));
        addAndMakeVisible (tab);
    }

    sliceTab.onClick = [this] { showPanel (Panel::slice); };
    padTab.onClick   = [this] { showPanel (Panel::pad); };
    arpTab.onClick   = [this] { showPanel (Panel::arp); };
    genTab.onClick   = [this] { showPanel (Panel::gen); };
    seqTab.onClick   = [this] { showPanel (Panel::seq); };
    evolveTab.onClick = [this] { showPanel (Panel::evolve); };
    kitTab.onClick    = [this] { showPanel (Panel::kit); };
    chopTab.onClick   = [this] { showPanel (Panel::chop); };
    chordTab.onClick  = [this] { showPanel (Panel::chord); };

    // ---- Chord panel (v1.9) ----
    chordTitle.setText ("CHORD", juce::dontSendNotification);
    chordTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    chordsMode.addItemList ({ "Chords: off", "Chords: harmonize slices", "Chords: chord pads" }, 1);
    chordsMode.setTooltip ("Harmonize: every pitched slice (and Keys mode) plays the song key's chord on its note; drums stay single. "
                           "Chord pads: pads 1-8 of each bank are the key's chords I..VII + octave, pads 9-16 the same one shape richer, "
                           "played with the chord sound (the Keys-mode slice)");
    attachCombo (chordsMode, ParamIDs::chords);
    for (auto* n : neuro::chordShapeNames) chordShapeBox.addItem (juce::String ("Shape: ") + n, chordShapeBox.getNumItems() + 1);
    attachCombo (chordShapeBox, ParamIDs::chordShape);
    chordShapeBox.setTooltip ("Chord shape stacked from the scale: triad, 7th, 9th, sus2, sus4, power (root-5th-octave), 7sus4");
    for (auto* n : neuro::chordVoicingNames) chordVoicingBox.addItem (juce::String ("Voicing: ") + n, chordVoicingBox.getNumItems() + 1);
    attachCombo (chordVoicingBox, ParamIDs::chordVoicing);
    chordVoicingBox.setTooltip ("Close: every tone as near its slice's pitch as possible (cleanest). Drop 2: the second-highest tone "
                                "an octave down (open, piano/guitar). Wide: the root an octave down");
    chordRenderBox.addItemList ({ "Pitch: keep length", "Pitch: resample" }, 1);
    attachCombo (chordRenderBox, ParamIDs::chordRender);
    chordRenderBox.setTooltip ("Keep length: chord tones are rendered in the background and keep the slice's timing. "
                               "Resample: instant, higher tones are shorter (classic sampler)");
    attachSlider (chordStrum, ParamIDs::chordStrum);
    chordStrum.setTextValueSuffix (" ms strum");
    chordStrum.setTextBoxStyle (juce::Slider::TextBoxRight, false, 90, 20);
    chordStrum.setTooltip ("Delay between chord tones, low to high (0 = all at once)");
    static constexpr const char* voiceLabels[] { "Root", "3rd", "5th", "7th/9th" };
    for (int v = 0; v < 4; ++v)
    {
        auto& box = chordVoiceBoxes[(size_t) v];
        box.addItem (juce::String (voiceLabels[v]) + ": same", 1);
        for (int i = 1; i <= neuro::numPads; ++i)
            box.addItem (juce::String (voiceLabels[v]) + ": slice " + juce::String (i), i + 1);
        attachCombo (box, ParamIDs::chordVoice[v]);
        box.setTooltip ("Timbre chords: play this chord tone with another slice (e.g. root = bass, 3rd = vocal, 5th = pad). "
                        "'Same' uses the slice being played");
    }
    chordUseSlice.setTooltip ("Chord pads (and Keys mode) play the slice selected on the waveform");
    chordUseSlice.onClick = [this]
    {
        if (const auto sel = waveform.getSelectedSlice(); sel >= 0)
            proc.setKeyboardSlice (sel);
        updateChordPanel();
    };
    for (auto* l : { &chordNow, &chordPadNames, &chordSound })
        l->setFont (juce::FontOptions (12.0f));

    // Theory brain: what comes next (from the last chord played), and whole progressions by mood.
    nextLabel.setText ("Next:", juce::dontSendNotification);
    nextLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    for (int i = 0; i < 4; ++i)
    {
        auto& b = nextChordButtons[(size_t) i];
        b.setTooltip ("The chords most likely to come next after the last one you played (learned from real progressions). Click to hear it");
        b.onClick = [this, i]
        {
            if (const auto d = nextChordDegrees[(size_t) i]; d >= 0)
            {
                proc.auditionChordDegree (d, true);  // one-shot chord (the note-off matters only in Gate mode)
                proc.auditionChordDegree (d, false);
            }
        };
    }
    moodBox.addItem ("Mood: smart", 1);
    {
        int id = 2;
        for (const auto& m : neuro::ProgressionBrain::moods())
            moodBox.addItem ("Mood: " + juce::String (m), id++);
    }
    moodBox.setSelectedId (1, juce::dontSendNotification);
    moodBox.setTooltip ("Smart: a progression walked from the learned 'what comes next' table. A mood: a real progression tagged with it");
    progLengthBox.addItemList ({ "4 chords", "8 chords" }, 1);
    progLengthBox.setSelectedId (1, juce::dontSendNotification);
    progLibraryOnly.setTooltip ("Pick from your own MASTER CHORD LIBRARY only (found at ~/Music/MP-Key/ChordLibrary.tsv)");
    generateButton.setTooltip ("Make a progression in the song key (press again for another)");
    generateButton.onClick = [this]
    {
        const auto mood = moodBox.getSelectedId() > 1 ? moodBox.getText().fromFirstOccurrenceOf ("Mood: ", false, false).toStdString() : std::string();
        currentProgression = proc.generateProgression (mood, progLengthBox.getSelectedId() == 2 ? 8 : 4, progressionSeed++, progLibraryOnly.getToggleState());
        showProgression();
    };
    progToSeqButton.setTooltip ("Write the progression into the selected SEQ pattern on chord pads (one chord per bar); press play in SEQ");
    progToSeqButton.onClick = [this]
    {
        if (currentProgression.degrees.empty()) generateButton.triggerClick();
        proc.progressionToSequencer (currentProgression, proc.getSelectedSeqPattern());
        progressionLabel.setText (progressionLabel.getText() + "   -> SEQ pattern " + juce::String (proc.getSelectedSeqPattern() + 1),
                                  juce::dontSendNotification);
    };
    chordMidiOutBox.addItem ("Chord MIDI out: off", 1);
    for (int c = 1; c <= 16; ++c) chordMidiOutBox.addItem ("Chord MIDI out: ch " + juce::String (c), c + 1);
    attachCombo (chordMidiOutBox, ParamIDs::chordMidiOut);
    chordMidiOutBox.setTooltip ("Send the chords you play as MIDI notes (plugin MIDI out and the Neuro Sampler Suite port), e.g. to GW-1");
    progressionLabel.setFont (juce::FontOptions (12.0f));
    nextLabel.setJustificationType (juce::Justification::centredRight);
    chordPadNames.setJustificationType (juce::Justification::topLeft);
    chordNow.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    for (auto* c : chordPanelComponents())
        addAndMakeVisible (c);

    // ---- Chop panel ----
    chopTitle.setText ("CHOP", juce::dontSendNotification);
    chopTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    chopMode.addItemList ({ "Chop: transients", "Chop: grid", "Chop: kit (drums -> pads)", "Chop: manual (clear)" }, 1);
    chopMode.setSelectedId (1, juce::dontSendNotification);
    chopMode.setTooltip ("Transients: a slice per hit. Grid: equal slices. Kit: recognise the drums and put them on pads. "
                         "Manual: one slice; double-click the waveform to chop (snaps to hits)");
    for (int n : { 4, 8, 16, 32, 64, 128 }) chopGrid.addItem (juce::String (n) + " slices", n);
    chopGrid.setSelectedId (16, juce::dontSendNotification);
    chopSensitivity.setRange (0.05, 1.0, 0.01);
    chopSensitivity.setValue (0.5, juce::dontSendNotification);
    chopSensitivity.setTooltip ("Transient sensitivity: more = more slices");
    chopButton.setTooltip ("Chop the sample with the selected mode");
    chopButton.onClick = [this]
    {
        auto s = proc.getSample();
        if (s == nullptr) { chopInfo.setText ("Load a sample first", juce::dontSendNotification); return; }
        switch (chopMode.getSelectedId())
        {
            case 1: proc.editSlices ([&] (auto& set) { set.setStarts (neuro::detectTransients (s->buffer.getArrayOfReadPointers(), s->buffer.getNumChannels(),
                                                                                               s->length(), s->sampleRate, (float) chopSensitivity.getValue())); }); break;
            case 2: proc.editSlices ([n = chopGrid.getSelectedId()] (auto& set) { set.grid (n); }); break;
            case 3: proc.deconstructLoop (proc.getSelectedSeqPattern(), 0.0, (float) chopSensitivity.getValue()); break;
            default: proc.editSlices ([] (auto& set) { set.reset (set.getTotalLength()); }); break;
        }
        updateChopPanel();
    };
    chopSnap.setToggleState (true, juce::dontSendNotification);
    chopSnap.setTooltip ("New and dragged slice markers snap to the nearest hit (magnetic chop)");
    chopSnap.onClick = [this] { waveform.snapToHits = chopSnap.getToggleState(); };
    slicesToPads.setTooltip ("Pads follow the slices again: slice 1 on A1, slice 2 on A2, ...");
    slicesToPads.onClick = [this] { proc.editPads ([this] (auto& b) { for (int i = 0; i < neuro::numPads; ++i) { b[i].name.clear(); b[i].colour = neuro::PadDefinition {}.colour; }
                                                                       b.followSlices = true; b.autoAssign (proc.getSlices()); }); updateChopPanel(); };
    chopKitToPads.setTooltip (kitToPads.getTooltip());
    chopKitToPads.onClick = [this] { proc.assignKitToPads(); updateChopPanel(); };
    levelsMode.addItemList ({ "16 Levels: off", "16 Levels: velocity", "16 Levels: tune" }, 1);
    levelsMode.setSelectedId (1, juce::dontSendNotification);
    levelsMode.setTooltip ("Put the selected slice on all 16 pads of the current bank, in 16 velocity levels or 16 semitones");
    levelsMode.onChange = [this]
    {
        if (const auto mode = levelsMode.getSelectedId() - 1; mode > 0 && waveform.getSelectedSlice() >= 0)
            proc.sixteenLevels (waveform.getSelectedSlice(), mode, currentBank);
        else if (mode > 0)
            chopInfo.setText ("Select a slice first", juce::dontSendNotification);
        levelsMode.setSelectedId (1, juce::dontSendNotification);
    };
    chopAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, ParamIDs::repeatGate, repeatGate));
    chopAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, ParamIDs::repeatSwing, repeatSwing));
    repeatGate.setComponentID (juce::String ("param:") + ParamIDs::repeatGate);
    repeatSwing.setComponentID (juce::String ("param:") + ParamIDs::repeatSwing);
    repeatGate.setTextValueSuffix (" % gate");
    repeatSwing.setTextValueSuffix (" % swing");
    for (auto* sl : { &repeatGate, &repeatSwing }) sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 86, 20);
    repeatGate.setTooltip ("Note Repeat gate: length of each hit. Short = stutter / glitch, even on long samples");
    repeatSwing.setTooltip ("Note Repeat swing: every second hit late (50 = straight)");
    attachButton (repeatLatch, ParamIDs::repeatLatch);
    repeatLatch.setTooltip ("Latch: pads keep repeating after you let go (turn off to stop)");
    repeatPad.onHold = [this] (bool down) { if (! repeatLock.getToggleState()) setRepeat (down); };
    repeatPad.setTooltip ("Hold to repeat: left-right = rate (1 bar .. 1/128), down-up = gate");

    // Jog chop: endless knobs; only their movement counts, so absolute controller knobs (MPK) work as jog wheels.
    for (auto [knob, side] : { std::pair { &jogLeft, 0 }, std::pair { &jogRight, 1 } })
    {
        knob->setRange (0.0, 127.0, 1.0);
        knob->setValue (64.0, juce::dontSendNotification);
        knob->setRotaryParameters (0.0f, juce::MathConstants<float>::twoPi, false); // a full circle: a wheel, not a pot
        knob->setMouseDragSensitivity (400);
        knob->onValueChange = [this, knob, side]
        {
            const auto v = knob->getValue();
            const auto delta = v - std::exchange (jogLast[(size_t) side], v);
            if (std::abs (delta) <= 24.0) // bigger jumps = a controller knob picked up at a new position: resync only
                jogMarker (side, delta);
        };
        knob->onDragEnd = [this, knob, side] { knob->setValue (64.0, juce::dontSendNotification); jogLast[(size_t) side] = 64.0; };
    }
    jogLeft.setTooltip ("Jog the selected slice's START: turn to move it very finely (MIDI-mappable; see Knobs on MPK)");
    jogRight.setTooltip ("Jog the selected slice's END (the next slice's start; on the last slice it cuts off the tail)");
    jogLeftLabel.setText ("START", juce::dontSendNotification);
    jogRightLabel.setText ("END", juce::dontSendNotification);
    for (auto* l : { &jogLeftLabel, &jogRightLabel, &jogInfo })
    {
        l->setFont (juce::FontOptions (11.0f));
        l->setJustificationType (l == &jogInfo ? juce::Justification::centredLeft : juce::Justification::centred);
    }
    jogStep.addItemList ({ "Step: 1 sample", "Step: 0.1 ms", "Step: 1 ms", "Step: 10 ms", "Step: follow zoom" }, 1);
    jogStep.setSelectedId (2, juce::dontSendNotification);
    jogStep.setTooltip ("How far one knob step moves the marker. The waveform zooms in around the marker while you jog");
    jogZero.setToggleState (true, juce::dontSendNotification);
    jogZero.setTooltip ("Land markers on the nearest zero crossing (clean, click-free chops)");
    jogMpk.setTooltip ("Put START / END on the MPK mini knobs K5 and K6 (off: K5/K6 go back to LFO depth / rate)");
    jogMpk.onClick = [this] { proc.setJogOnMpk (jogMpk.getToggleState()); };
    jogMpk.setToggleState (proc.isJogOnMpk(), juce::dontSendNotification);
    for (auto* c : chopPanelComponents())
        addAndMakeVisible (c);

    // ---- Kit panel ----
    for (auto* c : kitPanelComponents())
        addAndMakeVisible (c);

    kitTitle.setText ("KIT", juce::dontSendNotification);
    kitTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    kitInfo.setJustificationType (juce::Justification::topLeft);
    timbreMap.onSliceClicked = [this] (int index)
    {
        waveform.setSelectedSlice (index);
        timbreMap.selected = index;
        proc.stopAudition (proc.startSliceAudition (index));
        updateKitPanel();
    };

    sliceClass.addItem ("Class: detected", 1);
    for (int c = 0; c < neuro::numDrumClasses; ++c)
        sliceClass.addItem (juce::String ("Class: ") + neuro::drumClassName ((neuro::DrumClass) c), c + 2);
    sliceClass.setTooltip ("Override the detected class of the selected slice (routes it to that class's output)");
    sliceClass.setTextWhenNothingSelected ("Class: select a slice");
    sliceClass.onChange = [this]
    {
        const auto sel = waveform.getSelectedSlice();
        if (sel >= 0) proc.editSlices ([sel, cls = sliceClass.getSelectedId() - 2] (auto& set) { set.setDrumClass (sel, cls); });
    };

    laneClass.addItem ("Lane class: any", 1);
    for (int c = 0; c < neuro::numDrumClasses; ++c)
        laneClass.addItem (juce::String ("Lane class: ") + neuro::drumClassName ((neuro::DrumClass) c), c + 2);
    laneClass.setTooltip ("Timbre targets in the selected sequencer lane only pick slices of this class");
    laneClass.onChange = [this]
    {
        proc.editSeqPattern (proc.getSelectedSeqPattern(), [this, cls = laneClass.getSelectedId() - 2] (auto& pat)
                             { pat.lanes[(size_t) seqGrid.selectedLane].drumClass = cls; });
    };

    hitSensitivity.setRange (0.1, 1.0, 0.01);
    hitSensitivity.setValue (0.7, juce::dontSendNotification);
    hitSensitivity.setTooltip ("Hit detection sensitivity for the Loop Deconstructor");
    deconstructButton.setTooltip ("Slice the loop at its hits, classify each hit, and write a pattern with one lane per kit piece (keeps the groove)");
    deconstructButton.onClick = [this]
    {
        const auto r = proc.deconstructLoop (proc.getSelectedSeqPattern(), 0.0, (float) hitSensitivity.getValue());
        juce::String text;
        text << r.hits << " hits at " << juce::roundToInt (r.bpm) << " BPM -> " << r.steps << "-step pattern " << (proc.getSelectedSeqPattern() + 1) << ":";
        for (int c = 0; c < neuro::numDrumClasses; ++c)
            if (r.perClass[(size_t) c] > 0) text << "  " << neuro::drumClassName ((neuro::DrumClass) c) << " " << r.perClass[(size_t) c];
        kitInfo.setText (r.hits > 0 ? text : juce::String ("Load a loop first"), juce::dontSendNotification);
    };
    separateButton.setTooltip ("Split a mixed drum loop into Kick / Snare / Cymbals stems (NMF), find every drum's hits, "
                               "and build a pattern whose lanes play the isolated drums on their own outputs");
    separateButton.onClick = [this]
    {
        const auto r = proc.separateDrums (proc.getSelectedSeqPattern());
        juce::String text;
        text << r.hits << " hits at " << juce::roundToInt (r.bpm) << " BPM:";
        for (int c = 0; c < neuro::numDrumClasses; ++c)
            if (r.perClass[(size_t) c] > 0) text << "  " << neuro::drumClassName ((neuro::DrumClass) c) << " " << r.perClass[(size_t) c];
        if (r.taught) text << "  (taught kit)";
        kitInfo.setText (r.hits > 0 ? text + "  -> stems: " + r.stems.getFileName() : juce::String ("Load a drum loop first"), juce::dontSendNotification);
    };
    auto taughtText = [this]
    {
        const auto n = proc.getTaughtCounts();
        return juce::String ("Taught: kick ") + juce::String (n[0]) + ", snare " + juce::String (n[1]) + ", hat/cym " + juce::String (n[2]);
    };
    for (auto [button, component] : { std::pair { &teachKick, (int) neuro::nmf::kick }, { &teachSnare, (int) neuro::nmf::snare }, { &teachHat, (int) neuro::nmf::cymbals } })
    {
        button->setTooltip ("Teach Separate drums what this drum sounds like in this loop: select a slice on one clear hit, then click "
                            "(several examples are averaged)");
        button->onClick = [this, component, taughtText]
        {
            const auto sel = waveform.getSelectedSlice();
            kitInfo.setText (sel >= 0 && proc.teachDrum (component, sel) > 0 ? taughtText() + "  -> now Separate drums"
                                                                              : juce::String ("Select a slice on a hit of that drum first"),
                             juce::dontSendNotification);
        };
    }
    showStems.setTooltip ("The last stems (Split stems: Drums, Bass, Vocals, Other; Separate drums: Kick, Snare, Cymbals, Residual): "
                          "load one, go back to the original song, or show the WAVs in Finder to drag into Logic or Live");
    showStems.onClick = [this]
    {
        const auto folder = proc.getStemsFolder();
        auto files = folder.findChildFiles (juce::File::findFiles, false, "*.wav");
        files.sort();
        juce::PopupMenu menu;

        for (int i = 0; i < files.size(); ++i)
            menu.addItem (i + 1, "Load " + files[i].getFileNameWithoutExtension());

        if (const auto original = proc.getStemSource(); original.existsAsFile())
            menu.addItem (1000, "Load original: " + original.getFileNameWithoutExtension());

        menu.addSeparator();
        menu.addItem (2000, "Show in Finder");

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (showStems), [this, files, folder] (int result)
        {
            juce::String error;
            const auto file = result == 1000 ? proc.getStemSource() : result > 0 && result <= files.size() ? files[result - 1] : juce::File();

            if (result == 2000)
            {
                folder.createDirectory();
                folder.revealToUser();
            }
            else if (file.existsAsFile())
            {
                kitInfo.setText (proc.loadSample (file, error) ? "Loaded " + file.getFileName() : error, juce::dontSendNotification);
                waveform.repaint();
            }
        });
    };

    splitStemsButton.setTooltip ("AI (Demucs): split the loaded song into Drums, Bass, Vocals and Other WAVs, plus a second layer: "
                                 "Vocals, Drums, Lows and Mids (the rest of the music split at 200 Hz). First 8 min. "
                                 "Load one from Stems... First use downloads the model (84 MB). Click again to cancel.");
    splitStemsButton.onClick = [this]
    {
        using S = NeuroMPCProcessor::AiState;
        const auto state = proc.getAiState();

        if (state == S::extracting)
            proc.cancelAi();
        else if (state == S::downloading)
            return;
        else if (! NeuroMPCProcessor::isStemModelInstalled())
            proc.downloadStemModel();
        else if (! proc.startSplitStems())
            kitInfo.setText ("Load a song first", juce::dontSendNotification);
    };
    kitToPads.setTooltip ("Put the recognised drums on the pads: the best hit of each drum found, packed from A1 upward in "
                          "MPC order (Kick, Snare, Closed Hat, Open Hat, Toms, Crash, Ride, Perc, Tonal) with no empty pads; "
                          "the other hits on banks B+. Done automatically by Deconstruct and Separate drums");
    kitToPads.onClick = [this] { kitInfo.setText (juce::String (proc.assignKitToPads()) + " pads assigned (bank A = one of each drum, from A1)", juce::dontSendNotification); };
    attachButton (drumOutputs, ParamIDs::drumOutputs);
    drumOutputs.setTooltip ("Off: everything on the main output. On: each drum on its own output (Kick, Snare, ...). In Logic, load "
                            "Neuro Sampler Suite as Multi-Output and click + on the instrument channel to add the aux channels");
    teachClear.setTooltip ("Forget the taught examples (Separate drums uses its generic drum sounds)");
    teachClear.onClick = [this, taughtText] { proc.clearTaughtDrums(); kitInfo.setText (taughtText(), juce::dontSendNotification); };

    extractAiButton.setTooltip ("AI (Demucs): pull the drums out of a full song, then Separate drums on them. "
                                "First use downloads the model (84 MB). Click again to cancel.");
    extractAiButton.onClick = [this]
    {
        using S = NeuroMPCProcessor::AiState;
        const auto state = proc.getAiState();

        if (state == S::extracting)
            proc.cancelAi();
        else if (state == S::downloading)
            return;
        else if (! NeuroMPCProcessor::isDrumModelInstalled())
            proc.downloadDrumModel();
        else if (! proc.startExtractDrums())
            kitInfo.setText ("Load a song or loop first", juce::dontSendNotification);
    };

    retargetButton.setTooltip ("Turn exact-slice steps into timbre points: the pattern then re-orchestrates itself on any kit");
    retargetButton.onClick = [this]
    {
        kitInfo.setText (juce::String (proc.retargetPatternToTimbre (proc.getSelectedSeqPattern())) + " steps retargeted to timbre",
                         juce::dontSendNotification);
    };

    auto targetStep = [this] (int mode)
    {
        const auto sel = waveform.getSelectedSlice();
        const auto& slices = proc.getSlices().getSlices();
        const auto valid = sel >= 0 && sel < (int) slices.size();
        editSelectedSeqStep ([&] (auto& st)
        {
            st.sliceId = mode == 1 && valid ? slices[(size_t) sel].id : 0;
            st.timbreX = mode == 2 && valid ? slices[(size_t) sel].timbreX : -1.0f;
            st.timbreY = mode == 2 && valid ? slices[(size_t) sel].timbreY : -1.0f;
        });
        updateKitPanel();
    };
    stepToSlice.setTooltip ("Selected sequencer step plays the selected slice");
    stepToTimbre.setTooltip ("Selected sequencer step plays the nearest sound to the selected slice's timbre (any kit)");
    stepToPad.setTooltip ("Selected sequencer step plays its lane's pad again");
    stepToSlice.onClick  = [targetStep] { targetStep (1); };
    stepToTimbre.onClick = [targetStep] { targetStep (2); };
    stepToPad.onClick    = [targetStep] { targetStep (0); };

    for (int c = 0; c < neuro::numDrumClasses; ++c)
    {
        auto& knob = classLevels[(size_t) c];
        knobLabels.push_back (setupKnob (knob, *this, neuro::drumClassName ((neuro::DrumClass) c)));
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 14);
        attachSlider (knob, ParamIDs::classLevel[c]);
    }

    chordMode.addItemList ({ "Chord-Lock: off", "Chord-Lock: resample", "Chord-Lock: keep length" }, 1);
    chordInput.addItemList ({ "Chord from: non-pad notes", "Chord from: below split" }, 1);
    attachCombo (chordMode, ParamIDs::chordLock);
    attachCombo (chordInput, ParamIDs::chordInput);
    attachSlider (chordSplit, ParamIDs::chordSplit);

    for (auto [slider, name] : std::initializer_list<std::pair<juce::Slider*, const char*>> { { &hitSensitivity, "Hits" }, { &chordSplit, "Split" } })
    {
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        auto label = std::make_unique<juce::Label> (name, name);
        label->setFont (juce::FontOptions (11.0f));
        label->attachToComponent (slider, true);
        knobLabels.push_back (std::move (label));
    }

    // ---- SEQ additions: step condition, fill, undo ----
    stepCondition.addItemList ({ "Cond: always", "Cond: 1:2", "Cond: 2:2", "Cond: 1:3", "Cond: 2:3", "Cond: 3:3", "Cond: 1:4", "Cond: 2:4",
                                 "Cond: 3:4", "Cond: 4:4", "Cond: first", "Cond: not first", "Cond: fill", "Cond: not fill",
                                 "Cond: if previous", "Cond: if not previous" }, 1);
    stepCondition.setTooltip ("Trig condition for the selected step (A:B = plays on lane cycle A of every B)");
    stepCondition.onChange = [this]
    {
        static constexpr int ratios[][2] { { 1, 2 }, { 2, 2 }, { 1, 3 }, { 2, 3 }, { 3, 3 }, { 1, 4 }, { 2, 4 }, { 3, 4 }, { 4, 4 } };
        const auto id = stepCondition.getSelectedId();
        editSelectedSeqStep ([id] (auto& st)
        {
            using C = neuro::SeqCondition;
            st.condition = id == 1 ? C::always : id <= 10 ? C::ratio
                         : (C) ((int) C::first + (id - 11));
            if (id >= 2 && id <= 10) { st.condA = ratios[id - 2][0]; st.condB = ratios[id - 2][1]; }
        });
    };
    attachButton (seqFill, ParamIDs::seqFill);
    attachButton (clockIn, ParamIDs::clockIn);
    attachButton (clockOut, ParamIDs::clockOut);
    attachButton (linkPort, ParamIDs::linkPort);
    linkPort.setTooltip ("Open the virtual MIDI port 'Neuro Sampler Suite': MIDI-out lanes and clock for GW-1, KAOSS NEXUS or any app "
                         "(select 'Neuro Sampler Suite' as their MIDI input)");
    clockIn.setTooltip ("Follow MIDI clock (e.g. an MPC as master) when the host transport is not playing: Seq 'host transport', "
                        "arp and LFO sync then run in unison with it, Start / Stop / Song Position included");
    clockOut.setTooltip ("Send MIDI clock (24 PPQN + Start / Stop) from NEURO's transport, so an MPC set to sync to MIDI clock follows "
                         "(standalone: pick the MIDI output in Options > Audio/MIDI Settings)");
    seqFill.setTooltip ("Fill: steps with fill / not-fill conditions follow this switch");
    seqUndo.onClick = [this] { proc.undoSeqPattern (proc.getSelectedSeqPattern()); updateSeqPanel(); };
    seqRedo.onClick = [this] { proc.redoSeqPattern (proc.getSelectedSeqPattern()); updateSeqPanel(); };

    // ---- Evolve panel ----
    for (auto* c : evolvePanelComponents())
        addAndMakeVisible (c);

    for (auto [label, text] : { std::pair { &evolveTitle, "TRANSFORM" }, { &mutateTitle, "MUTATE" }, { &weaveTitle, "WEAVE" } })
    {
        label->setText (text, juce::dontSendNotification);
        label->setFont (juce::FontOptions (13.0f, juce::Font::bold));
    }

    genomeInfo.setJustificationType (juce::Justification::topLeft);
    genomeInfo.setColour (juce::Label::backgroundColourId, panel);
    evolveScope.addItemList ({ "Selected lane", "All lanes" }, 1);
    evolveScope.setSelectedId (1, juce::dontSendNotification);
    velocityCurve.addItemList ({ "Ramp up", "Ramp down", "Downbeats", "Offbeats", "Flat" }, 1);
    velocityCurve.setSelectedId (3, juce::dontSendNotification);

    static constexpr auto always = NeuroMPCProcessor::Undo::always;
    xReverse.onClick  = [this] { forEachScopedLane ([] (auto& l, int) { neuro::pattern::reverse (l); }, always); };
    xLeft.onClick     = [this] { forEachScopedLane ([] (auto& l, int) { neuro::pattern::rotate (l, -1); }, always); };
    xRight.onClick    = [this] { forEachScopedLane ([] (auto& l, int) { neuro::pattern::rotate (l, 1); }, always); };
    xDouble.onClick   = [this] { forEachScopedLane ([] (auto& l, int) { neuro::pattern::doubleLength (l); }, always); };
    xHalve.onClick    = [this] { forEachScopedLane ([] (auto& l, int) { neuro::pattern::halve (l); }, always); };
    xExpand.onClick   = [this] { forEachScopedLane ([] (auto& l, int) { neuro::pattern::expand (l); }, always); };
    xContract.onClick = [this] { forEachScopedLane ([] (auto& l, int) { neuro::pattern::contract (l); }, always); };
    curveDepth.setRange (0.0, 1.0, 0.01);
    curveDepth.setValue (1.0, juce::dontSendNotification);
    applyCurve.onClick = [this]
    {
        const auto curve = (neuro::pattern::VelocityCurve) (velocityCurve.getSelectedId() - 1);
        forEachScopedLane ([curve, d = (float) curveDepth.getValue()] (auto& l, int) { neuro::pattern::applyVelocityCurve (l, curve, d); }, always);
    };
    offbeatChance.setRange (0, 100, 1);
    offbeatChance.setValue (60, juce::dontSendNotification);
    offbeatChance.setTextValueSuffix (" %");
    applyProfile.onClick = [this]
    {
        forEachScopedLane ([chance = (float) offbeatChance.getValue() / 100.0f] (auto& l, int) { neuro::pattern::applyProbabilityProfile (l, chance); }, always);
    };

    const char* geneNames[] { "Rhythm", "Velocity", "Pitch", "Groove", "Chance", "Ratchet", "Gate" };

    for (size_t g = 0; g < geneToggles.size(); ++g)
    {
        geneToggles[g].setButtonText (geneNames[g]);
        geneToggles[g].setToggleState (g < 3, juce::dontSendNotification);
        geneToggles[g].setTooltip ("Genes Mutate may change and Take genes copies; unticked genes are preserved exactly");
    }

    for (auto [slider, lo, hi, step, value] : std::initializer_list<std::tuple<juce::Slider*, double, double, double, double>> {
             { &mutIntensity, 0, 100, 1, 30 }, { &mutPreserve, 0, 100, 1, 50 }, { &mutDensity, -100, 100, 1, 0 },
             { &mutPitch, 0, 24, 1, 7 }, { &mutVelocity, 0, 100, 1, 30 }, { &mutTiming, 0, 50, 1, 15 }, { &mutSeed, 1, 9999, 1, 1 } })
    {
        slider->setRange (lo, hi, step);
        slider->setValue (value, juce::dontSendNotification);
    }

    mutateButton.setTooltip ("Mutate the selected genes (seeded); the seed then advances so the next click gives a new variation");
    mutateButton.onClick = [this]
    {
        const auto index = proc.getSelectedSeqPattern();
        compareSnapshot = proc.getSeqPattern (index);
        compareIndex = index;
        neuro::pattern::MutationSettings m;
        m.intensity = (float) mutIntensity.getValue() / 100.0f;
        m.preservation = (float) mutPreserve.getValue() / 100.0f;
        m.densityBias = (float) mutDensity.getValue() / 100.0f;
        m.pitchRange = (int) mutPitch.getValue();
        m.velocityRange = (float) mutVelocity.getValue() / 100.0f;
        m.timingRange = (float) mutTiming.getValue() / 100.0f;
        m.seed = (uint32_t) mutSeed.getValue();
        m.genes = 0;

        for (size_t g = 0; g < geneToggles.size(); ++g)
            m.genes |= geneToggles[g].getToggleState() ? (1u << g) : 0u;

        forEachScopedLane ([&m] (auto& l, int lane) { auto lm = m; lm.seed = m.seed * 131u + (uint32_t) lane; neuro::pattern::mutate (l, lm); }, always);
        mutSeed.setValue (juce::jlimit (1.0, 9999.0, mutSeed.getValue() + 1.0), juce::dontSendNotification);
        compareButton.setButtonText ("A/B: B");
    };
    compareButton.setTooltip ("Compare: swap between the pattern before the last mutation (A) and after (B)");
    compareButton.onClick = [this]
    {
        if (! compareSnapshot || compareIndex != proc.getSelectedSeqPattern())
            return;

        auto current = proc.getSeqPattern (compareIndex);
        proc.editSeqPattern (compareIndex, [this] (auto& pat) { pat = *compareSnapshot; }, NeuroMPCProcessor::Undo::none);
        compareSnapshot = current;
        compareButton.setButtonText (compareButton.getButtonText() == "A/B: B" ? "A/B: A" : "A/B: B");
    };

    for (int i = 1; i <= NeuroMPCProcessor::numSeqPatterns; ++i)
        donorPattern.addItem ("from pattern " + juce::String (i), i);

    donorPattern.setSelectedId (2, juce::dontSendNotification);
    combineButton.setTooltip ("Pattern Genome: take the ticked genes from another pattern (lane by lane), keep the rest");
    combineButton.onClick = [this]
    {
        const auto& donor = proc.getSeqPattern (donorPattern.getSelectedId() - 1);
        uint32_t genes = 0;

        for (size_t g = 0; g < geneToggles.size(); ++g)
            genes |= geneToggles[g].getToggleState() ? (1u << g) : 0u;

        forEachScopedLane ([&donor, genes] (auto& l, int lane)
        {
            neuro::pattern::express (l, neuro::pattern::combine (neuro::pattern::extract (l),
                                                                 neuro::pattern::extract (donor.lanes[(size_t) lane]), genes));
        }, always);
    };
    evolveUndo.onClick = [this] { proc.undoSeqPattern (proc.getSelectedSeqPattern()); updateEvolvePanel(); };
    evolveRedo.onClick = [this] { proc.redoSeqPattern (proc.getSelectedSeqPattern()); updateEvolvePanel(); };

    for (auto* box : { &weaveAccent, &weaveFill, &weavePitch })
    {
        box->addItem (box == &weaveAccent ? "Accents: none" : box == &weaveFill ? "Fills: none" : "Pitch: none", 1);

        for (int i = 1; i <= NeuroMPCProcessor::numSeqPatterns; ++i)
            box->addItem ((box == &weaveAccent ? "Accents from " : box == &weaveFill ? "Fills from " : "Pitch from ") + juce::String (i), i + 1);
    }

    for (auto [box, id] : std::initializer_list<std::pair<juce::ComboBox*, const char*>> {
             { &weaveAccent, ParamIDs::weaveAccent }, { &weaveFill, ParamIDs::weaveFill }, { &weavePitch, ParamIDs::weavePitch } })
        attachCombo (*box, id);

    attachSlider (weaveAmount, ParamIDs::weaveAccentAmount);
    attachSlider (weaveEvery, ParamIDs::weaveFillEvery);

    for (auto [slider, name] : std::initializer_list<std::pair<juce::Slider*, const char*>> {
             { &curveDepth, "Depth" }, { &offbeatChance, "Offbeat" }, { &mutIntensity, "Intensity" }, { &mutPreserve, "Preserve" },
             { &mutDensity, "Density" }, { &mutPitch, "Pitch +/-" }, { &mutVelocity, "Vel +/-" }, { &mutTiming, "Time +/-" },
             { &mutSeed, "Seed" }, { &weaveAmount, "Amount" }, { &weaveEvery, "Every" } })
    {
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
        auto label = std::make_unique<juce::Label> (name, name);
        label->setFont (juce::FontOptions (11.0f));
        label->attachToComponent (slider, true);
        knobLabels.push_back (std::move (label));
    }

    // ---- Sequencer panel ----
    for (auto* c : seqPanelComponents())
        addAndMakeVisible (c);

    seqTitle.setText ("SEQUENCER", juce::dontSendNotification);
    seqTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));

    for (int i = 1; i <= NeuroMPCProcessor::numSeqPatterns; ++i)
        seqPatternBox.addItem ("Pattern " + juce::String (i), i);

    seqModeBox.addItemList ({ "Seq: off", "Seq: host transport", "Seq: free running" }, 1);
    seqRateBox.addItemList ({ "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 1);

    for (auto [box, id] : std::initializer_list<std::pair<juce::ComboBox*, const char*>> {
             { &seqPatternBox, ParamIDs::seqPattern }, { &seqModeBox, ParamIDs::seqMode }, { &seqRateBox, ParamIDs::seqRate } })
        attachCombo (*box, id);

    attachSlider (seqSwing, ParamIDs::seqSwing);
    seqPatternBox.onChange = [this] { updateSeqPanel(); };

    seqName.setEditable (true);
    seqName.setColour (juce::Label::outlineColourId, panel.brighter (0.3f));
    seqName.setTooltip ("Pattern name (double-click to edit)");
    seqName.onTextChange = [this]
    {
        proc.editSeqPattern (proc.getSelectedSeqPattern(), [t = seqName.getText().toStdString()] (auto& pat) { pat.name = t; });
    };

    seqDuplicate.setTooltip ("Copy this pattern to the next empty slot and select it");
    seqDuplicate.onClick = [this]
    {
        const auto current = proc.getSelectedSeqPattern();

        for (int i = 1; i < NeuroMPCProcessor::numSeqPatterns; ++i)
        {
            const auto target = (current + i) % NeuroMPCProcessor::numSeqPatterns;

            if (proc.getSeqPattern (target).isEmpty())
            {
                const auto copy = proc.getSeqPattern (current);
                proc.editSeqPattern (target, [&copy] (auto& pat) { pat = copy; });
                seqPatternBox.setSelectedId (target + 1); // updates the parameter through the attachment
                return;
            }
        }
    };
    seqClear.onClick = [this] { proc.editSeqPattern (proc.getSelectedSeqPattern(), [] (auto& pat) { pat = {}; }); updateSeqPanel(); };

    for (int i = 0; i < 4; ++i)
    {
        auto& b = stepPageButtons[(size_t) i];
        b.setButtonText (juce::String (i * 16 + 1) + "-" + juce::String (i * 16 + 16));
        b.setRadioGroupId (3);
        b.setClickingTogglesState (true);
        b.setColour (juce::TextButton::buttonOnColourId, accent.darker (0.3f));
        b.onClick = [this, i] { seqGrid.stepPage = i; seqGrid.repaint(); };
    }

    stepPageButtons[0].setToggleState (true, juce::dontSendNotification);
    lanePageButton.onClick = [this]
    {
        seqGrid.lanePage = 1 - seqGrid.lanePage;
        lanePageButton.setButtonText (seqGrid.lanePage == 0 ? "Lanes 1-8" : "Lanes 9-16");
        seqGrid.repaint();
    };
    seqGrid.onSelectionChanged = [this] { updateSeqPanel(); };

    stepVelocity.setRange (1, 127, 1);
    stepGate.setRange (5, 100, 1);
    stepGate.setTextValueSuffix (" %");
    stepChance.setRange (0, 100, 1);
    stepChance.setTextValueSuffix (" %");
    stepRatchet.setRange (1, 4, 1);
    stepMicro.setRange (-50, 50, 1);
    stepMicro.setTextValueSuffix (" %");
    stepMicro.setTooltip ("Microtiming: shift this step early/late by up to half a step");
    stepPitch.setRange (-24, 24, 0.01);
    stepPitch.setTextValueSuffix (" st");
    stepVelocity.onValueChange = [this] { editSelectedSeqStep ([v = (float) stepVelocity.getValue() / 127.0f] (auto& st) { st.velocity = v; }); };
    stepGate.onValueChange     = [this] { editSelectedSeqStep ([v = (float) stepGate.getValue() / 100.0f] (auto& st) { st.gate = v; }); };
    stepChance.onValueChange   = [this] { editSelectedSeqStep ([v = (float) stepChance.getValue() / 100.0f] (auto& st) { st.probability = v; }); };
    stepRatchet.onValueChange  = [this] { editSelectedSeqStep ([v = (int) stepRatchet.getValue()] (auto& st) { st.ratchet = v; }); };
    stepMicro.onValueChange    = [this] { editSelectedSeqStep ([v = (float) stepMicro.getValue() / 100.0f] (auto& st) { st.micro = v; }); };
    stepPitch.onValueChange    = [this] { editSelectedSeqStep ([v = (float) stepPitch.getValue()] (auto& st) { st.pitch = v; }); };

    for (int note = 0; note < 128; ++note)
        laneNote.addItem ("Lane note: " + juce::MidiMessage::getMidiNoteName (note, true, true, 3), note + 1);

    laneNote.setTooltip ("Note this lane plays (pads mode: the pad on that note)");
    laneNote.onChange = [this]
    {
        proc.editSeqPattern (proc.getSelectedSeqPattern(), [this, n = laneNote.getSelectedId() - 1] (auto& pat)
                             { pat.lanes[(size_t) seqGrid.selectedLane].note = n; });
    };
    // Lane output: id 1 = sampler; 2..17 = MIDI ch 1..16; 18..33 = sampler + MIDI ch 1..16.
    laneOut.addItem ("Out: sampler", 1);
    for (int c = 1; c <= 16; ++c) laneOut.addItem ("Out: MIDI ch " + juce::String (c), 1 + c);
    for (int c = 1; c <= 16; ++c) laneOut.addItem ("Out: sampler + MIDI ch " + juce::String (c), 17 + c);
    laneOut.setTooltip ("Where this lane plays: the sampler, MIDI out (plugin MIDI output and the 'Neuro Sampler Suite' port, e.g. to GW-1), or both");
    laneOut.onChange = [this]
    {
        const auto id = laneOut.getSelectedId();
        proc.editSeqPattern (proc.getSelectedSeqPattern(), [this, id] (auto& pat)
        {
            auto& lane = pat.lanes[(size_t) seqGrid.selectedLane];
            lane.output = id <= 1 ? 0 : id <= 17 ? 1 : 2;
            lane.midiChannel = id <= 1 ? lane.midiChannel : id <= 17 ? id - 1 : id - 17;
        });
    };
    laneLength.setRange (1, neuro::SeqLane::maxSteps, 1);
    laneLength.setTooltip ("Steps in this lane; lanes of different lengths run as polymeters");
    laneLength.onValueChange = [this]
    {
        proc.editSeqPattern (proc.getSelectedSeqPattern(), [this, n = (int) laneLength.getValue()] (auto& pat)
                             { pat.lanes[(size_t) seqGrid.selectedLane].length = n; });
    };

    for (auto [slider, name] : std::initializer_list<std::pair<juce::Slider*, const char*>> {
             { &seqSwing, "Swing" }, { &stepVelocity, "Vel" }, { &stepGate, "Gate" }, { &stepChance, "Chance" },
             { &stepRatchet, "Ratchet" }, { &stepMicro, "Micro" }, { &stepPitch, "Pitch" }, { &laneLength, "Length" } })
    {
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        auto label = std::make_unique<juce::Label> (name, name);
        label->setFont (juce::FontOptions (11.0f));
        label->attachToComponent (slider, true);
        knobLabels.push_back (std::move (label));
    }
    waveform.onSliceClicked = [this] { if (activePanel == Panel::slice || activePanel == Panel::pad) showPanel (Panel::slice); };

    // ---- Generative panel ----
    for (auto* c : genPanelComponents())
        addAndMakeVisible (c);

    genTitle.setText ("PATTERN", juce::dontSendNotification);
    genTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    rulesList.setJustificationType (juce::Justification::topLeft);
    rulesList.setColour (juce::Label::backgroundColourId, panel);

    for (int i = 0; i < neuro::ArpProgram::maxSteps; ++i)
    {
        auto& b = stepButtons[(size_t) i];
        b.setTooltip ("Click: on/rest. Shift-click: accent. Alt-click: ratchet x1-x4");
        b.onClick = [this, i]
        {
            const auto mods = juce::ModifierKeys::getCurrentModifiers();
            proc.editArpProgram ([&] (auto& prog)
            {
                auto& step = prog.steps[(size_t) i];

                if (mods.isShiftDown())     step.accent = ! step.accent;
                else if (mods.isAltDown())  step.ratchet = step.ratchet % 4 + 1;
                else                        step.on = ! step.on;
            });
            updateGenPanel();
        };
    }

    patternLength.setRange (1, neuro::ArpProgram::maxSteps, 1);
    patternLength.onValueChange = [this] { proc.editArpProgram ([v = (int) patternLength.getValue()] (auto& prog) { prog.length = v; }); };
    euclidPulses.setRange (0, neuro::ArpProgram::maxSteps, 1);
    euclidPulses.setValue (5, juce::dontSendNotification);
    euclidRotate.setRange (0, neuro::ArpProgram::maxSteps - 1, 1);
    euclidButton.setTooltip ("Spread the pulses evenly over the pattern length (Euclidean rhythm)");
    euclidButton.onClick = [this]
    {
        proc.editArpProgram ([this] (auto& prog) { prog.euclid ((int) euclidPulses.getValue(), prog.length, (int) euclidRotate.getValue()); });
        updateGenPanel();
    };
    allOnButton.onClick = [this]
    {
        proc.editArpProgram ([] (auto& prog) { for (auto& st : prog.steps) st = {}; });
        updateGenPanel();
    };

    for (auto [slider, id] : std::initializer_list<std::pair<juce::Slider*, const char*>> {
             { &arpPhrase, ParamIDs::arpPhrase }, { &arpVariation, ParamIDs::arpVariation }, { &arpReturn, ParamIDs::arpReturn },
             { &arpAccent, ParamIDs::arpAccent }, { &arpHumanTime, ParamIDs::arpHumanTime }, { &arpHumanVel, ParamIDs::arpHumanVel } })
        attachSlider (*slider, id);

    for (auto [button, id] : std::initializer_list<std::pair<juce::Button*, const char*>> {
             { &varyPitch, ParamIDs::arpVaryPitch }, { &varyVelocity, ParamIDs::arpVaryVel }, { &varyRhythm, ParamIDs::arpVaryRhythm } })
        attachButton (*button, id);

    ruleWhen.addItemList ({ "Step N of every", "Steps from N of every", "Phrase end (last N)", "Chance (N %)" }, 1);
    ruleWhen.setSelectedId (1, juce::dontSendNotification);
    ruleAction.addItemList ({ "Transpose", "Rest", "Accent", "Ratchet", "Passing tone" }, 1);
    ruleAction.setSelectedId (1, juce::dontSendNotification);
    ruleN.setRange (1, 100, 1);
    ruleN.setValue (4, juce::dontSendNotification);
    ruleOffset.setRange (1, 16, 1);
    ruleOffset.setValue (1, juce::dontSendNotification);
    ruleAmount.setRange (-24, 24, 1);
    ruleAmount.setValue (12, juce::dontSendNotification);
    addRule.onClick = [this]
    {
        neuro::ArpRule r;
        r.when = (neuro::ArpRule::When) (ruleWhen.getSelectedId() - 1);
        r.n = (int) ruleN.getValue();
        r.offset = (int) ruleOffset.getValue() - 1; // UI counts steps from 1
        r.action = (neuro::ArpRule::Action) (ruleAction.getSelectedId() - 1);
        r.amount = (int) ruleAmount.getValue();
        proc.editArpProgram ([r] (auto& prog) { prog.addRule (r); });
        updateGenPanel();
    };
    removeRule.onClick = [this] { proc.editArpProgram ([] (auto& prog) { prog.numRules = juce::jmax (0, prog.numRules - 1); }); updateGenPanel(); };
    clearRules.onClick = [this] { proc.editArpProgram ([] (auto& prog) { prog.numRules = 0; }); updateGenPanel(); };

    // Grammar presets: ordinary, editable rules (shown in the list below).
    grammarPresets.addItemList ({ "Octave climb", "Passing tones", "Phrase-end fill", "Accents 3-3-2", "Stutter & drop", "Call & answer" }, 1);
    grammarPresets.setTextWhenNothingSelected ("Grammar preset...");
    grammarPresets.onChange = [this]
    {
        using W = neuro::ArpRule::When;
        using A = neuro::ArpRule::Action;
        std::vector<neuro::ArpRule> rules;

        switch (grammarPresets.getSelectedId())
        {
            case 1: rules = { { W::range, 8, 4, A::transpose, 12, true } }; break;
            case 2: rules = { { W::every, 2, 1, A::passing, 1, true } }; break;
            case 3: rules = { { W::phraseEnd, 2, 0, A::ratchet, 3, true }, { W::phraseEnd, 1, 0, A::transpose, 12, true } }; break;
            case 4: rules = { { W::every, 8, 0, A::accent, 0, true }, { W::every, 8, 3, A::accent, 0, true }, { W::every, 8, 6, A::accent, 0, true } }; break;
            case 5: rules = { { W::chance, 15, 0, A::ratchet, 2, true }, { W::chance, 10, 0, A::rest, 0, true } }; break;
            case 6: rules = { { W::range, 16, 8, A::transpose, -12, true }, { W::every, 16, 15, A::passing, -1, true } }; break;
            default: return;
        }

        proc.editArpProgram ([&] (auto& prog) { prog.numRules = 0; for (auto& r : rules) prog.addRule (r); });
        grammarPresets.setSelectedId (0, juce::dontSendNotification);
        updateGenPanel();
    };

    for (auto [slider, name] : std::initializer_list<std::pair<juce::Slider*, const char*>> {
             { &patternLength, "Length" }, { &euclidPulses, "Pulses" }, { &euclidRotate, "Rotate" }, { &arpPhrase, "Phrase" },
             { &arpVariation, "Variation" }, { &arpReturn, "Return" }, { &arpAccent, "Accent" }, { &arpHumanTime, "Feel ms" },
             { &arpHumanVel, "Feel vel" }, { &ruleN, "N" }, { &ruleOffset, "Step" }, { &ruleAmount, "Amount" } })
    {
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        auto label = std::make_unique<juce::Label> (name, name);
        label->setFont (juce::FontOptions (11.0f));
        label->attachToComponent (slider, true);
        knobLabels.push_back (std::move (label));
    }

    // ---- Arp panel ----
    for (auto* c : arpPanelComponents())
        addAndMakeVisible (c);

    arpTitle.setText ("ARPEGGIATOR", juce::dontSendNotification);
    arpTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    arpDirection.addItemList ({ "Up", "Down", "Up-Down", "Down-Up", "As played", "Reverse played", "Random",
                                "Random (no repeat)", "Chord", "Octave cycle", "Scale run", "Harmonic series",
                                "Tonnetz walk", "Chord tones" }, 1);
    arpRate.addItemList ({ "1/1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 1);
    arpRetrigger.addItemList ({ "Retrig: off", "Retrig: first note", "Retrig: every note" }, 1);
    arpOn.setTooltip ("Arpeggiate held notes and pads (sample-accurate; follows host tempo and transport)");
    arpLatch.setTooltip ("Keep playing after keys are released, until a new chord is played");

    for (auto [box, id] : std::initializer_list<std::pair<juce::ComboBox*, const char*>> {
             { &arpDirection, ParamIDs::arpDirection }, { &arpRate, ParamIDs::arpRate }, { &arpRetrigger, ParamIDs::arpRetrigger } })
        attachCombo (*box, id);

    for (auto [button, id] : std::initializer_list<std::pair<juce::Button*, const char*>> { { &arpOn, ParamIDs::arpOn }, { &arpLatch, ParamIDs::arpLatch } })
        attachButton (*button, id);

    for (auto [slider, id, name] : std::initializer_list<std::tuple<juce::Slider*, const char*, const char*>> {
             { &arpGate, ParamIDs::arpGate, "Gate" }, { &arpSwing, ParamIDs::arpSwing, "Swing" }, { &arpChance, ParamIDs::arpChance, "Chance" },
             { &arpOctaves, ParamIDs::arpOctaves, "Octaves" }, { &arpRepeats, ParamIDs::arpRepeats, "Repeat" },
             { &arpVelocity, ParamIDs::arpVelocity, "Velocity" }, { &arpSeed, ParamIDs::arpSeed, "Seed" } })
    {
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 20);
        attachSlider (*slider, id);
        auto label = std::make_unique<juce::Label> (name, name);
        label->setFont (juce::FontOptions (11.0f));
        label->attachToComponent (slider, true);
        knobLabels.push_back (std::move (label));
    }

    // ---- Pad panel ----
    for (auto* c : padPanelComponents())
        addAndMakeVisible (c);

    padTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    padName.setEditable (true);
    padName.setColour (juce::Label::outlineColourId, panel.brighter (0.3f));
    padName.setTooltip ("Pad name (double-click to edit)");
    padName.onTextChange = [this] { editSelectedPad ([t = padName.getText().toStdString()] (auto& d) { d.name = t; }); };

    padSlice.onChange = [this]
    {
        const auto id = padSlice.getSelectedId();
        const auto& sl = proc.getSlices().getSlices();
        const auto sliceId = id >= 2 && id - 2 < (int) sl.size() ? sl[(size_t) id - 2].id : 0;
        proc.editPads ([this, sliceId] (auto& bank) { bank.assign (selectedPad, sliceId); });
    };

    for (int note = 0; note < 128; ++note)
        padNote.addItem (juce::MidiMessage::getMidiNoteName (note, true, true, 3) + " (" + juce::String (note) + ")", note + 1);

    padNote.setTooltip ("MIDI note that triggers this pad (several pads may share a note to layer)");
    padNote.onChange = [this] { editSelectedPad ([n = padNote.getSelectedId() - 1] (auto& d) { d.note = n; }); };

    padChoke.addItem ("No choke", 1);

    for (int c = 1; c <= 16; ++c)
        padChoke.addItem ("Choke " + juce::String (c), c + 1);

    padChoke.setTooltip ("Pads in the same choke group cut each other off (e.g. open/closed hi-hat)");
    padChoke.onChange = [this] { editSelectedPad ([c = padChoke.getSelectedId() - 1] (auto& d) { d.chokeGroup = c; }); };

    padGain.setRange (-48.0, 12.0, 0.1);
    padGain.setTextValueSuffix (" dB");
    padGain.onValueChange = [this] { editSelectedPad ([v = (float) padGain.getValue()] (auto& d) { d.gain = juce::Decibels::decibelsToGain (v, -48.0f); }); };
    padPitch.setRange (-24.0, 24.0, 0.01);
    padPitch.setTextValueSuffix (" st");
    padPitch.onValueChange = [this] { editSelectedPad ([v = (float) padPitch.getValue()] (auto& d) { d.pitch = v; }); };
    padVelocity.setRange (0.0, 1.0, 0.01);
    padVelocity.setTooltip ("Velocity sensitivity: 0 = always full level, 1 = level follows velocity");
    padVelocity.onValueChange = [this] { editSelectedPad ([v = (float) padVelocity.getValue()] (auto& d) { d.velocitySensitivity = v; }); };

    for (auto [slider, name] : { std::pair { &padGain, "Level" }, { &padPitch, "Tune" }, { &padVelocity, "Vel" } })
    {
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
        auto label = std::make_unique<juce::Label> (name, name);
        label->setFont (juce::FontOptions (11.0f));
        label->attachToComponent (slider, true);
        knobLabels.push_back (std::move (label));
    }

    padLearn.setClickingTogglesState (true);
    padLearn.setColour (juce::TextButton::buttonOnColourId, accent);
    padLearn.setTooltip ("Assign the next incoming MIDI note to this pad");
    padLearn.onClick = [this] { learnBaseline = padLearn.getToggleState() ? proc.getMidiNoteCount() : -1; };

    padColour.onClick = [this]
    {
        static constexpr uint32_t palette[] { 0xff2a2f3a, 0xffc0392b, 0xffd35400, 0xfff1c40f, 0xff27ae60, 0xff16a085, 0xff2980b9, 0xff8e44ad };
        const auto current = proc.getPads()[selectedPad].colour;
        auto next = palette[0];

        for (size_t i = 0; i < std::size (palette); ++i)
            if (palette[i] == current)
                next = palette[(i + 1) % std::size (palette)];

        editSelectedPad ([next] (auto& d) { d.colour = next; });
    };

    padCopy.onClick      = [this] { copiedPad = selectedPad; };
    padPaste.onClick     = [this] { if (copiedPad >= 0) proc.editPads ([this] (auto& b) { b.copy (copiedPad, selectedPad); }); };
    padDuplicate.onClick = [this]
    {
        int target = -1;
        proc.editPads ([this, &target] (auto& b) { target = b.duplicate (selectedPad); });

        if (target >= 0)
        {
            currentBank = target / neuro::padsPerBank;
            bankButtons[(size_t) currentBank].setToggleState (true, juce::dontSendNotification);
            selectPad (target);
        }
    };
    padClear.onClick      = [this] { proc.editPads ([this] (auto& b) { b.clear (selectedPad); }); };
    padAutoAssign.onClick = [this] { proc.editPads ([this] (auto& b) { b.followSlices = true; b.autoAssign (proc.getSlices()); }); };
    padAutoAssign.setTooltip ("Pad n plays slice n, and keeps following slice edits until a pad is assigned by hand");

    sensitivity.setRange (0.0, 1.0);
    sensitivity.setValue (0.6, juce::dontSendNotification);
    sensitivity.setTooltip ("Transient sensitivity");

    for (int n : { 4, 8, 16, 32, 64, 128 })
        gridDivisions.addItem (juce::String (n) + " slices", n);

    gridDivisions.setSelectedId (16, juce::dontSendNotification);
    playMode.addItemList ({ "One-Shot", "Gate" }, 1);

    for (auto [knob, id, name] : std::initializer_list<std::tuple<juce::Slider*, const char*, const char*>> {
             { &gain, ParamIDs::gain, "Gain" }, { &attack, ParamIDs::attack, "Attack" }, { &release, ParamIDs::release, "Release" },
             { &transpose, ParamIDs::transpose, "Transpose" }, { &fineTune, ParamIDs::fineTune, "Fine" },
             { &bendRange, ParamIDs::bendRange, "Bend" }, { &lfoDepth, ParamIDs::lfoDepth, "LFO Depth" },
             { &lfoRate, ParamIDs::lfoRate, "LFO Rate" }, { &lfoPhase, ParamIDs::lfoPhase, "LFO Phase" } })
    {
        knobLabels.push_back (setupKnob (*knob, *this, name));
        attachSlider (*knob, id);
    }

    keyMode.addItemList ({ "Pads", "Keys" }, 1);
    keyMode.setTooltip ("Pads: note n plays slice n, starting at C-2 (the lowest key) on A1. Keys: the selected slice plays chromatically from its root");

    for (const auto& sc : neuro::scales)
        scale.addItem (sc.name, scale.getNumItems() + 1);

    for (int pc = 0; pc < 12; ++pc)
        scaleRoot.addItem (neuro::pitchClassName (pc), pc + 1);

    scale.setTooltip ("Song scale: set from the detected key when you load a sample. Keys mode and the arp snap to it");
    scaleRoot.setTooltip ("Song key: set from the detected key when you load a sample (Key... > Lock keeps your own)");
    playKey.addItem ("Play in: original", 1);

    for (int pc = 0; pc < 12; ++pc)
        playKey.addItem (juce::String ("Play in ") + neuro::pitchClassName (pc), pc + 2);

    playKey.setTooltip ("Move every musical slice from the song key to this key by the smallest shift (keeps length)");
    keyMenu.setTooltip ("Detected key, Song Key Lock, and how a key change moves slices");
    keyMenu.onClick = [this] { showKeyMenu(); };
    keyMenu.setComponentID ("nomap"); // opens a menu; its settings are host parameters (mappable as such)
    lfoShape.addItemList ({ "Sine", "Triangle", "Saw", "Square", "S&H" }, 1);
    lfoSync.addItemList ({ "Free", "1 bar", "1/2", "1/4", "1/8", "1/16" }, 1);

    for (auto [box, id] : std::initializer_list<std::pair<juce::ComboBox*, const char*>> {
             { &playMode, ParamIDs::playMode }, { &keyMode, ParamIDs::keyMode }, { &scale, ParamIDs::scale },
             { &scaleRoot, ParamIDs::scaleRoot }, { &lfoShape, ParamIDs::lfoShape }, { &lfoSync, ParamIDs::lfoSync },
             { &playKey, ParamIDs::playKey } })
        attachCombo (*box, id);

    // ---- Presets and relinking ----
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setTooltip ("Presets are saved in ~/Library/Audio/Presets/NEURO MPC");
    presetBox.onChange = [this]
    {
        const auto index = presetBox.getSelectedId() - 1;

        if (juce::isPositiveAndBelow (index, presetFiles.size()) && ! proc.loadPreset (presetFiles[index]))
            lastError = "Could not load preset " + presetFiles[index].getFileName();
    };
    savePresetButton.setTooltip ("Save the current state (sample reference, slices, pads, arp, sequencer, parameters) as a preset");
    savePresetButton.onClick = [this]
    {
        auto* window = new juce::AlertWindow ("Save preset", "Preset name:", juce::MessageBoxIconType::NoIcon, this);
        window->addTextEditor ("name", proc.getCurrentPresetName());
        window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        window->enterModalState (true, juce::ModalCallbackFunction::create ([this, window] (int result)
        {
            if (result == 1 && ! proc.savePreset (window->getTextEditorContents ("name")))
                lastError = "Could not save the preset";

            refreshPresets();
        }), true);
    };
    relinkButton.setTooltip ("Locate the missing sample: pick the file, or a folder to search");
    relinkButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Locate " + juce::File (proc.getMissingSamplePath()).getFileName(), juce::File(),
                                                       proc.formats.getWildcardForAllFormats());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto target = fc.getResult();

                                  if (target.isDirectory())
                                      target = proc.findMissingSampleIn (target);

                                  lastError.clear();

                                  if (! target.existsAsFile())
                                      lastError = "Not found: " + juce::File (proc.getMissingSamplePath()).getFileName();
                                  else if (! proc.relinkSample (target, lastError))
                                      lastError = "Relink failed: " + lastError;
                              });
    };
    refreshPresets();

    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load sample", juce::File(), proc.formats.getWildcardForAllFormats());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult().existsAsFile())
                                      load (fc.getResult());
                              });
    };

    autoButton.onClick = [this]
    {
        if (auto s = proc.getSample())
        {
            auto onsets = neuro::detectTransients (s->buffer.getArrayOfReadPointers(), s->buffer.getNumChannels(),
                                                   s->length(), s->sampleRate, (float) sensitivity.getValue());
            proc.editSlices ([&] (auto& set) { set.setStarts (std::move (onsets)); });
        }
    };

    gridButton.onClick  = [this] { proc.editSlices ([n = gridDivisions.getSelectedId()] (auto& set) { set.grid (n); }); };
    clearButton.onClick = [this] { proc.editSlices ([] (auto& set) { set.reset (set.getTotalLength()); }); };

    stretch.setRange (neuro::SliceSet::minStretch, neuro::SliceSet::maxStretch, 0.001);
    stretch.setSkewFactorFromMidPoint (1.0);
    stretch.setTextValueSuffix (" x");
    stretch.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
    stretch.setTooltip ("Time-stretch ratio: output duration = original x ratio (pitch preserved)");
    stretch.onValueChange = [this] { setSelectedStretch ((float) stretch.getValue()); };
    halfButton.onClick   = [this] { setSelectedStretch ((float) stretch.getValue() * 0.5f); };
    doubleButton.onClick = [this] { setSelectedStretch ((float) stretch.getValue() * 2.0f); };
    resetButton.onClick  = [this] { setSelectedStretch (1.0f); };
    allButton.onClick    = [this] { setSelectedStretch ((float) stretch.getValue(), true); };

    preserveTransients.setTooltip ("Stretch each transient-delimited segment separately: keeps drum attacks tight, no pre-echo");
    preserveTransients.onClick = [this]
    {
        const auto sel = waveform.getSelectedSlice();

        if (sel >= 0 && sel < proc.getSlices().size())
            proc.editSlices ([sel, on = preserveTransients.getToggleState()] (auto& set) { set.setPreserveTransients (sel, on); });
    };

    rootNote.addItem ("Root: detected", 1);

    for (int note = 0; note < 128; ++note)
        rootNote.addItem ("Root: " + juce::MidiMessage::getMidiNoteName (note, true, true, 3), note + 2);

    rootNote.setTooltip ("Manual pitch correction: overrides the detected pitch for this slice");
    rootNote.onChange = [this]
    {
        const auto sel = waveform.getSelectedSlice();

        if (sel >= 0 && sel < proc.getSlices().size())
            proc.editSlices ([sel, id = rootNote.getSelectedId()] (auto& set) { set.setRootNote (sel, id <= 1 ? -1.0f : (float) (id - 2)); });
    };

    sliceTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    targetSeconds.setEditable (true);
    targetSeconds.setTooltip ("Target duration in seconds (sets the ratio)");
    targetSeconds.setColour (juce::Label::outlineColourId, panel.brighter (0.3f));
    targetSeconds.onTextChange = [this]
    {
        const auto sel = waveform.getSelectedSlice();
        auto sample = proc.getSample();

        if (sample != nullptr && sel >= 0 && sel < proc.getSlices().size())
        {
            const auto original = (double) proc.getSlices().getSlices()[(size_t) sel].length() / sample->sampleRate;
            const auto target = targetSeconds.getText().getDoubleValue();

            if (target > 0.0 && original > 0.0)
                setSelectedStretch ((float) (target / original));
        }
    };

    info.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    info.setJustificationType (juce::Justification::topLeft);

    // ---- MIDI Learn ----
    for (auto* c : { &midiLearnButton, &midiMenuButton })
    {
        c->setComponentID ("nomap"); // the learn controls themselves are not mappable
        addAndMakeVisible (c);
    }

    midiLearnButton.setClickingTogglesState (true);
    midiLearnButton.setColour (juce::TextButton::buttonOnColourId, juce::Colours::green.darker (0.2f));
    midiLearnButton.setTooltip ("MIDI Learn: click a control, then move a knob or hit a pad/key on your controller. Right-click removes a mapping");
    midiLearnButton.onClick = [this] { setMidiLearnMode (midiLearnButton.getToggleState()); };
    midiMenuButton.setTooltip ("MIDI options: controller templates, pad bank follow, pad channel, clear mappings");
    midiMenuButton.onClick = [this] { showMidiMenu(); };
    addChildComponent (learnOverlay);
    registerMappables();

    showPanel (Panel::slice);
    setResizable (true, true);
    setResizeLimits (1040, 780, 2400, 1600);
    setSize (1140, 840);
    skinBox.addItemList ({ "Skin: auto", "NEON 2K5", "3842", "GOLD" }, 1);
    skinBox.setSelectedId (proc.uiSkin + 1, juce::dontSendNotification);
    skinBox.setTooltip ("Auto: the look follows the mode (sampling = NEON 2K5, sequencing = 3842, pads = GOLD). Or pick one to keep");
    skinBox.onChange = [this] { proc.uiSkin = skinBox.getSelectedId() - 1; applySkin (true); };
    addAndMakeVisible (skinBox);
    setLookAndFeel (&skinLook);
    applySkin (false);

    startTimerHz (30);
}

NeuroMPCEditor::~NeuroMPCEditor()
{
    setLookAndFeel (nullptr);
    stopTimer();
    proc.stopMidiLearn();
    proc.stopPadLayoutLearn();
    proc.clearUiTargets();

    // Attachments reference controls declared after them; destroy them first, or closing the editor would make them
    // unregister from already-destroyed sliders/buttons/selectors.
    sliderAttachments.clear();
    comboAttachments.clear();
    buttonAttachments.clear();
    knobLabels.clear();
}

void NeuroMPCEditor::attachSlider (juce::Slider& s, const char* paramId)
{
    s.setComponentID (juce::String ("param:") + paramId);
    sliderAttachments.push_back (std::make_unique<SliderAttachment> (proc.apvts, paramId, s));
}

void NeuroMPCEditor::attachCombo (juce::ComboBox& c, const char* paramId)
{
    c.setComponentID (juce::String ("param:") + paramId);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, paramId, c));
}

void NeuroMPCEditor::attachButton (juce::Button& b, const char* paramId)
{
    b.setComponentID (juce::String ("param:") + paramId);
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, paramId, b));
}

// Gives every control that is not a host parameter a stable "ui:" ID and registers them with the processor, so MIDI
// mappings survive closing/reopening the editor and project reloads.
void NeuroMPCEditor::registerMappables()
{
    auto id = [] (juce::Component& c, const juce::String& name) { c.setComponentID ("ui:" + name); };

    for (auto [c, name] : std::initializer_list<std::pair<juce::Component*, const char*>> {
             { &loadButton, "sample.load" }, { &libraryButton, "view.library" }, { &autoButton, "slice.auto" }, { &sensitivity, "slice.sensitivity" },
             { &gridDivisions, "slice.gridDivisions" }, { &gridButton, "slice.grid" }, { &clearButton, "slice.clear" },
             { &presetBox, "preset.select" }, { &savePresetButton, "preset.save" }, { &relinkButton, "sample.relink" },
             { &stretch, "slice.stretch" }, { &halfButton, "slice.stretchHalf" }, { &doubleButton, "slice.stretchDouble" },
             { &resetButton, "slice.stretchReset" }, { &allButton, "slice.stretchAll" }, { &preserveTransients, "slice.preserveTransients" },
             { &rootNote, "slice.root" }, { &octaveDown, "slice.octaveDown" }, { &octaveUp, "slice.octaveUp" },
             { &fineCents, "slice.fine" }, { &pitchMode, "slice.pitchMode" },
             { &sliceTab, "view.slice" }, { &padTab, "view.pad" }, { &arpTab, "view.arp" }, { &genTab, "view.gen" },
             { &seqTab, "view.seq" }, { &evolveTab, "view.evolve" },
             { &padSlice, "pad.slice" }, { &padNote, "pad.note" }, { &padChoke, "pad.choke" }, { &padGain, "pad.level" },
             { &padPitch, "pad.tune" }, { &padVelocity, "pad.velocity" }, { &padLearn, "pad.learnNote" }, { &padColour, "pad.colour" },
             { &padCopy, "pad.copy" }, { &padPaste, "pad.paste" }, { &padDuplicate, "pad.duplicate" }, { &padClear, "pad.clear" },
             { &padAutoAssign, "pad.autoAssign" },
             { &patternLength, "gen.length" }, { &euclidPulses, "gen.euclidPulses" }, { &euclidRotate, "gen.euclidRotate" },
             { &euclidButton, "gen.euclid" }, { &allOnButton, "gen.allOn" }, { &ruleWhen, "gen.ruleWhen" }, { &ruleN, "gen.ruleN" },
             { &ruleOffset, "gen.ruleStep" }, { &ruleAction, "gen.ruleAction" }, { &ruleAmount, "gen.ruleAmount" },
             { &addRule, "gen.addRule" }, { &removeRule, "gen.removeRule" }, { &clearRules, "gen.clearRules" },
             { &grammarPresets, "gen.grammarPreset" },
             { &seqDuplicate, "seq.duplicate" }, { &seqClear, "seq.clear" }, { &lanePageButton, "seq.lanePage" },
             { &seqUndo, "seq.undo" }, { &seqRedo, "seq.redo" }, { &stepCondition, "seq.stepCondition" }, { &laneNote, "seq.laneNote" }, { &laneOut, "seq.laneOut" },
             { &stepVelocity, "seq.stepVelocity" }, { &stepGate, "seq.stepGate" }, { &stepChance, "seq.stepChance" },
             { &stepRatchet, "seq.stepRatchet" }, { &stepMicro, "seq.stepMicro" }, { &stepPitch, "seq.stepPitch" },
             { &laneLength, "seq.laneLength" },
             { &evolveScope, "evolve.scope" }, { &velocityCurve, "evolve.velocityCurve" }, { &donorPattern, "evolve.donor" },
             { &xReverse, "evolve.reverse" }, { &xLeft, "evolve.shiftLeft" }, { &xRight, "evolve.shiftRight" },
             { &xDouble, "evolve.double" }, { &xHalve, "evolve.halve" }, { &xExpand, "evolve.expand" }, { &xContract, "evolve.contract" },
             { &applyCurve, "evolve.applyCurve" }, { &applyProfile, "evolve.applyProfile" }, { &mutateButton, "evolve.mutate" },
             { &compareButton, "evolve.compare" }, { &combineButton, "evolve.takeGenes" }, { &evolveUndo, "evolve.undo" },
             { &evolveRedo, "evolve.redo" }, { &curveDepth, "evolve.curveDepth" }, { &offbeatChance, "evolve.offbeatChance" },
             { &mutIntensity, "evolve.intensity" }, { &mutPreserve, "evolve.preserve" }, { &mutDensity, "evolve.density" },
             { &mutPitch, "evolve.pitchRange" }, { &mutVelocity, "evolve.velocityRange" }, { &mutTiming, "evolve.timingRange" },
             { &mutSeed, "evolve.seed" }, { &kitTab, "view.kit" }, { &sliceClass, "kit.sliceClass" }, { &laneClass, "kit.laneClass" },
             { &hitSensitivity, "kit.hitSensitivity" }, { &deconstructButton, "kit.deconstruct" }, { &separateButton, "kit.separate" }, { &retargetButton, "kit.retarget" },
             { &stepToSlice, "kit.stepToSlice" }, { &stepToTimbre, "kit.stepToTimbre" }, { &stepToPad, "kit.stepToPad" },
             { &extractAiButton, "kit.extractAi" }, { &teachKick, "kit.teachKick" }, { &teachSnare, "kit.teachSnare" }, { &teachHat, "kit.teachHat" }, { &teachClear, "kit.teachClear" }, { &showStems, "kit.showStems" }, { &kitToPads, "kit.toPads" }, { &repeatLock, "repeat.lock" }, { &skinBox, "view.skin" },
             { &chopTab, "view.chop" }, { &chopMode, "chop.mode" }, { &chopGrid, "chop.grid" }, { &chopSensitivity, "chop.sensitivity" },
             { &chopButton, "chop.go" }, { &chopSnap, "chop.snap" }, { &slicesToPads, "chop.slicesToPads" }, { &chopKitToPads, "chop.kitToPads" },
             { &levelsMode, "chop.levels" }, { &jogLeft, "chop.jogStart" }, { &jogRight, "chop.jogEnd" }, { &jogStep, "chop.jogStep" },
             { &jogZero, "chop.jogZeroCross" }, { &jogMpk, "chop.jogOnMpk" }, { &splitStemsButton, "kit.splitStems" }, { &chordTab, "view.chord" },
             { &chordUseSlice, "chord.useSlice" }, { &generateButton, "chord.generate" }, { &progToSeqButton, "chord.toSeq" },
             { &moodBox, "chord.mood" }, { &progLengthBox, "chord.progLength" }, { &progLibraryOnly, "chord.libraryOnly" },
             { &nextChordButtons[0], "chord.next1" }, { &nextChordButtons[1], "chord.next2" }, { &nextChordButtons[2], "chord.next3" },
             { &nextChordButtons[3], "chord.next4" } })
        id (*c, name);

    for (int pc = 0; pc < 12; ++pc)
        id (noteButtons[(size_t) pc], juce::String ("slice.note") + neuro::pitchClassName (pc));

    for (int i = 0; i < neuro::ArpProgram::maxSteps; ++i)
        id (stepButtons[(size_t) i], "gen.step" + juce::String (i + 1));

    for (int i = 0; i < 4; ++i)
        id (stepPageButtons[(size_t) i], "seq.page" + juce::String (i + 1));

    for (size_t g = 0; g < geneToggles.size(); ++g)
        id (geneToggles[g], "evolve.gene." + geneToggles[g].getButtonText().toLowerCase());

    // Bank buttons select a pad bank directly (works with the editor closed): param:padBank@n.
    for (int b = 0; b < neuro::numBanks; ++b)
        bankButtons[(size_t) b].setComponentID (juce::String ("param:") + ParamIDs::padBank + "@" + juce::String (b));

    std::vector<std::string> ids;
    uiControls.clear();

    for (auto* c : getMappableControls())
        if (c->getComponentID().startsWith ("ui:"))
        {
            uiControls.push_back (c);
            ids.push_back (c->getComponentID().toStdString());
        }

    lastMappedValue.assign (uiControls.size(), 0.0f);
    proc.setUiTargets (std::move (ids), [this] (int index, float value) { runMappedAction (index, value); });
}

std::vector<juce::Component*> NeuroMPCEditor::getMappableControls() const
{
    std::vector<juce::Component*> result;
    std::function<void (const juce::Component&)> walk = [&] (const juce::Component& parent)
    {
        for (auto* child : parent.getChildren())
        {
            const auto cid = child->getComponentID();

            if (cid.startsWith ("param:") || cid.startsWith ("ui:"))
                result.push_back (child);
            else
                walk (*child);
        }
    };

    walk (*this);
    return result;
}

int NeuroMPCEditor::countUnmappableControls() const
{
    int missing = 0;
    std::function<void (const juce::Component&)> walk = [&] (const juce::Component& parent)
    {
        for (auto* child : parent.getChildren())
        {
            const auto cid = child->getComponentID();
            const auto isControl = dynamic_cast<juce::Button*> (child) != nullptr || dynamic_cast<juce::Slider*> (child) != nullptr
                                   || dynamic_cast<juce::ComboBox*> (child) != nullptr;

            if (cid.startsWith ("param:") || cid.startsWith ("ui:") || cid == "nomap")
                continue; // mapped controls (their internal parts are part of the control)

            if (isControl)
            {
                DBG ("Unmappable control: " << child->getName() << " " << typeid (*child).name());
                ++missing;
            }

            walk (*child);
        }
    };

    walk (*this);
    return missing;
}

// Runs a mapped "ui:" control from MIDI (message thread). Buttons fire on a note or a CC rising past 64;
// sliders follow the CC (respecting their skew); selectors pick by CC position or step to the next item on a note.
void NeuroMPCEditor::runMappedAction (int index, float value)
{
    if (! juce::isPositiveAndBelow (index, (int) uiControls.size()))
        return;

    // MIDI can reach controls on hidden tabs: sync every panel with the model first, so a control acts from its
    // true current value (a stale hidden slider would otherwise ignore a CC that matches its stale position).
    updateSlicePanel();
    updatePadPanel();
    updateGenPanel();
    updateSeqPanel();
    updateEvolvePanel();

    auto* c = uiControls[(size_t) index];
    const auto previous = std::exchange (lastMappedValue[(size_t) index], value);

    if (! c->isEnabled())
        return;

    if (auto* b = dynamic_cast<juce::Button*> (c))
    {
        if (value >= 0.0f && ! (value >= 0.5f && previous < 0.5f))
            return;

        if (b->getClickingTogglesState())
        {
            const auto shouldBeOn = b->getRadioGroupId() != 0 || ! b->getToggleState();

            if (shouldBeOn != b->getToggleState())
                b->setToggleState (shouldBeOn, juce::sendNotificationSync);
            else if (b->onClick)
                b->onClick();
        }
        else if (b->onClick)
        {
            b->onClick();
        }
    }
    else if (auto* s = dynamic_cast<juce::Slider*> (c))
    {
        if (value >= 0.0f)
            s->setValue (s->proportionOfLengthToValue (value), juce::sendNotificationSync);
    }
    else if (auto* box = dynamic_cast<juce::ComboBox*> (c))
    {
        const auto n = box->getNumItems();

        if (n > 0)
            box->setSelectedItemIndex (value < 0.0f ? (box->getSelectedItemIndex() + 1) % n : juce::roundToInt (value * (float) (n - 1)),
                                       juce::sendNotificationSync);
    }
}

void NeuroMPCEditor::setMidiLearnMode (bool on)
{
    midiLearnButton.setToggleState (on, juce::dontSendNotification);
    learnOverlay.setVisible (on);
    learnOverlay.toFront (false);

    if (! on)
        proc.stopMidiLearn();
}

void NeuroMPCEditor::showMidiMenu()
{
    auto* follow = proc.apvts.getParameter (ParamIDs::padBankFollow);
    auto* channel = proc.apvts.getParameter (ParamIDs::padChannel);
    juce::PopupMenu channels;

    for (int c = 0; c <= 16; ++c)
        channels.addItem (100 + c, c == 0 ? juce::String ("Any channel") : "Channel " + juce::String (c), true,
                          juce::roundToInt (channel->convertFrom0to1 (channel->getValue())) == c);

    juce::PopupMenu menu;
    menu.addItem (1, "MIDI Learn mode", true, midiLearnButton.getToggleState());
    menu.addSeparator();
    menu.addItem (2, "Akai MPK mini mk2 template (measured: knobs CC 1-8, pads on ch 1)");
    menu.addItem (5, proc.getPadLayoutLearnProgress() >= 0 ? "Stop learning hardware pad layout" : "Learn hardware pad layout (hit your 16 pads in NEURO pad order)");
    menu.addItem (3, "Hardware pads follow the selected bank", true, follow->getValue() >= 0.5f);
    menu.addSubMenu ("Pad MIDI channel", channels);
    menu.addSeparator();
    menu.addItem (4, "Clear all MIDI mappings", ! proc.getMidiMap().getBindings().empty());

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (midiMenuButton), [this, follow, channel] (int result)
    {
        if (result == 1)      setMidiLearnMode (! midiLearnButton.getToggleState());
        else if (result == 2) proc.applyMpkMiniMk2Template();
        else if (result == 5)
        {
            if (proc.getPadLayoutLearnProgress() >= 0)
                proc.stopPadLayoutLearn();
            else
            {
                proc.startPadLayoutLearn();
                setMidiLearnMode (true);
            }
        }
        else if (result == 3) follow->setValueNotifyingHost (follow->getValue() >= 0.5f ? 0.0f : 1.0f);
        else if (result == 4) proc.editMidiMap ([] (auto& map) { map.clear(); });
        else if (result >= 100) channel->setValueNotifyingHost (channel->convertTo0to1 ((float) (result - 100)));

        learnOverlay.repaint();
    });
}

juce::Component* NeuroMPCEditor::LearnOverlay::controlAt (juce::Point<int> p) const
{
    juce::Component* best = nullptr;

    for (auto* c : editor.getMappableControls())
    {
        if (! c->isShowing())
            continue;

        const auto area = getLocalArea (c, c->getLocalBounds());

        if (area.contains (p) && (best == nullptr || area.getWidth() * area.getHeight() < best->getWidth() * best->getHeight()))
            best = c;
    }

    return best;
}

void NeuroMPCEditor::LearnOverlay::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.25f));
    const auto target = editor.proc.getMidiLearnTarget();
    g.setFont (10.0f);

    for (auto* c : editor.getMappableControls())
    {
        if (! c->isShowing())
            continue;

        const auto area = getLocalArea (c, c->getLocalBounds()).toFloat().reduced (1.0f);
        const auto mapped = editor.proc.describeMidiBindings (c->getComponentID());
        const auto learning = c->getComponentID() == target;
        g.setColour (learning ? juce::Colour (0xffff8a3d) : mapped.isNotEmpty() ? juce::Colours::limegreen : juce::Colours::white.withAlpha (0.35f));
        g.drawRoundedRectangle (area, 3.0f, learning ? 2.5f : 1.2f);

        if (mapped.isNotEmpty())
            g.drawText (mapped.upToFirstOccurrenceOf (",", false, false), area.toNearestInt(), juce::Justification::bottomRight);
    }

    const auto banner = getLocalBounds().removeFromBottom (24);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.fillRect (banner);
    g.setColour (juce::Colours::white);
    g.setFont (13.0f);
    const auto layout = editor.proc.getPadLayoutLearnProgress();
    g.drawText (layout >= 0 ? "Learning hardware pads: hit hardware pad " + juce::String (layout + 1)
                                  + " of 16 (NEURO order: bottom-left = 1, left to right, bottom row first; switch the controller's pad bank for 9-16)"
              : target.isNotEmpty() ? "Now move a knob or hit a pad/key on your controller to map " + target.fromFirstOccurrenceOf (":", false, false)
                                    : juce::String ("MIDI Learn: click a control to map it (right-click removes its mapping). Click MIDI Learn again to finish."),
                banner, juce::Justification::centred);
}

void NeuroMPCEditor::LearnOverlay::mouseDown (const juce::MouseEvent& e)
{
    if (editor.midiLearnButton.getBounds().contains (e.getPosition()))
    {
        editor.proc.stopPadLayoutLearn();
        editor.setMidiLearnMode (false);
        return;
    }

    if (editor.proc.getPadLayoutLearnProgress() >= 0)
        return; // hitting hardware pads, not clicking controls

    if (auto* c = controlAt (e.getPosition()))
    {
        const auto cid = c->getComponentID();

        if (e.mods.isPopupMenu())
        {
            editor.proc.editMidiMap ([&] (auto& map) { map.removeTarget (cid.toStdString()); });
            editor.proc.stopMidiLearn();
        }
        else
        {
            editor.proc.startMidiLearn (cid);
        }
    }

    repaint();
}

void NeuroMPCEditor::load (const juce::File& file)
{
    lastError.clear();

    // Loading the missing file (same name) is a relink: its saved slices come back.
    const auto missing = proc.getMissingSamplePath();
    const auto ok = missing.isNotEmpty() && file.getFileName() == juce::File (missing).getFileName()
                        ? proc.relinkSample (file, lastError)
                        : proc.loadSample (file, lastError);

    if (! ok)
        updateInfo();
}

void NeuroMPCEditor::refreshPresets()
{
    presetFiles = proc.getPresets();
    presetBox.clear (juce::dontSendNotification);

    for (int i = 0; i < presetFiles.size(); ++i)
        presetBox.addItem (presetFiles[i].getFileNameWithoutExtension(), i + 1);

    for (int i = 0; i < presetFiles.size(); ++i)
        if (presetFiles[i].getFileNameWithoutExtension() == proc.getCurrentPresetName())
            presetBox.setSelectedId (i + 1, juce::dontSendNotification);
}

void NeuroMPCEditor::updateSampleBpm()
{
    if (sampleBpm.isBeingEdited())
        return;

    using S = NeuroMPCProcessor::TempoSource;
    const auto bpm = proc.getSampleTempo();
    const auto source = proc.getSampleTempoSource();
    const auto text = bpm > 0.0 ? juce::String (bpm, std::abs (bpm - std::round (bpm)) < 0.05 ? 0 : 1) + " BPM" : juce::String ("-- BPM");
    sampleBpm.setText (text, juce::dontSendNotification);
    sampleBpm.setColour (juce::Label::textColourId, bpm > 0.0 ? juce::Colours::white : juce::Colours::white.withAlpha (0.45f));
    const auto from = source == S::file ? "from the file's tempo tag" : source == S::name ? "from the file name"
                    : source == S::detected ? "measured from the audio" : source == S::manual ? "typed by you" : "";
    sampleBpm.setTooltip (bpm > 0.0 ? "The sample's own tempo (" + juce::String (from) + "). With Tempo lock on it is stretched to the song tempo ("
                                          + juce::String (proc.getLastHostBpm(), 1) + " BPM). Double-click to type the right tempo; type 0 to stop following."
                                    : juce::String ("No tempo: this sample plays at its own speed (one-shots, tones). Double-click to type its tempo "
                                                    "and Tempo lock will stretch it to the song."));
}

void NeuroMPCEditor::filesDropped (const juce::StringArray& files, int, int)
{
    // One audio file: load it to slice and play. Several files, or a folder: into the Key Bank, analysed and filed by key.
    if (files.size() == 1 && ! juce::File (files[0]).isDirectory())
    {
        load (juce::File (files[0]));
        return;
    }

    if (! files.isEmpty())
    {
        showLibrary (true);
        libraryPanel.importToBank (files);
    }
}

void NeuroMPCEditor::showKeyMenu()
{
    const auto locked = proc.apvts.getRawParameterValue (ParamIDs::songKeyLock)->load() > 0.5f;
    const auto resample = proc.apvts.getRawParameterValue (ParamIDs::keyShiftMode)->load() > 0.5f;
    const auto all = proc.apvts.getRawParameterValue (ParamIDs::keyShiftScope)->load() > 0.5f;
    bool fromStems = false;
    const auto best = proc.getBestKeyEstimate (&fromStems, true);
    juce::PopupMenu m;
    auto keyName = [] (int pc, bool minor) { return juce::String (neuro::pitchClassName (pc)) + (minor ? " minor" : " major"); };
    const auto named = proc.getNamedKey();
    if (named)
        m.addItem (10, "Use key from file name: " + keyName (named->first, named->second));
    m.addItem (1, best ? "Use detected key: " + juce::String (neuro::pitchClassName (best->candidates[0].tonic))
                             + (best->candidates[0].minor ? " minor" : " major") + (fromStems ? " (stems)" : "")
                             + (best->status == neuro::KeyEstimate::Status::key ? "" : " (best guess)")
                       : juce::String ("No key detected"),
               best.has_value());
    // The detector's runners-up: when it's wrong, the right key is usually one of these (often a fifth away).
    if (best)
        for (int c = 1; c < 3; ++c)
            m.addItem (10 + c, "  or: " + keyName (best->candidates[(size_t) c].tonic, best->candidates[(size_t) c].minor));
    m.addItem (2, "Lock song key (don't set it on load)", true, locked);
    m.addSeparator();
    m.addSectionHeader ("Play In: key change");
    m.addItem (3, "Keep length (time-stretch quality)", true, ! resample);
    m.addItem (4, "Resample (classic: faster and higher)", true, resample);
    m.addItem (5, "Move musical slices (skip drums)", true, ! all);
    m.addItem (6, "Move all slices", true, all);

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (keyMenu), [this] (int result)
    {
        auto set = [this] (const char* id, float value)
        {
            auto* p = proc.apvts.getParameter (id);
            p->setValueNotifyingHost (p->convertTo0to1 (value));
        };

        switch (result)
        {
            case 1: proc.applyDetectedKey(); break;
            case 10: if (const auto k = proc.getNamedKey()) proc.setSongKey (k->first, k->second); break;
            case 11: case 12:
                if (const auto b = proc.getBestKeyEstimate (nullptr, true))
                    proc.setSongKey (b->candidates[(size_t) (result - 10)].tonic, b->candidates[(size_t) (result - 10)].minor);
                break;
            case 2: set (ParamIDs::songKeyLock, proc.apvts.getRawParameterValue (ParamIDs::songKeyLock)->load() > 0.5f ? 0.0f : 1.0f); break;
            case 3: set (ParamIDs::keyShiftMode, 0.0f); break;
            case 4: set (ParamIDs::keyShiftMode, 1.0f); break;
            case 5: set (ParamIDs::keyShiftScope, 0.0f); break;
            case 6: set (ParamIDs::keyShiftScope, 1.0f); break;
            default: break;
        }

        updateInfo();
    });
}

void NeuroMPCEditor::updateInfo()
{
    juce::String text;

    if (auto s = proc.getSample())
        text << s->file.getFileName() << "\n"
             << juce::String ((double) s->length() / s->sampleRate, 2) << " s  |  " << s->sampleRate << " Hz  |  "
             << s->buffer.getNumChannels() << " ch\n"
             << proc.getSlices().size() << " slices  |  selected: "
             << (waveform.getSelectedSlice() >= 0 ? juce::String (waveform.getSelectedSlice() + 1) : juce::String ("-"));

    if (const auto* a = proc.getSampleAnalysis())
    {
        bool fromStems = false;
        const auto best = proc.getBestKeyEstimate (&fromStems);
        text << "\nSample pitch: " << describePitch (a->pitch) << "\nKey: " << (fromStems ? describeKey (*best) + " (from stems)" : describeKey (a->key));

        const auto root = (int) proc.apvts.getRawParameterValue (ParamIDs::scaleRoot)->load();
        const auto scaleIndex = juce::jlimit (0, (int) neuro::scales.size() - 1, (int) proc.apvts.getRawParameterValue (ParamIDs::scale)->load());
        text << "\nSong key: " << neuro::pitchClassName (root) << " " << neuro::scales[(size_t) scaleIndex].name;

        if (proc.apvts.getRawParameterValue (ParamIDs::songKeyLock)->load() > 0.5f)
            text << " (locked)";

        if (const auto shift = proc.getKeyShift(); shift != 0)
            text << "  >  playing in " << neuro::pitchClassName (proc.getEffectiveKeyRoot()) << " (" << (shift > 0 ? "+" : "") << shift << " st)";
    }
    else if (proc.getSample() != nullptr)
        text << "\nAnalysing...";
    else
        text << "No sample loaded";

    if (lastError.isNotEmpty())
        text << "\n" << lastError;
    else if (proc.getMissingSamplePath().isNotEmpty())
        text << "\n" << proc.getMissingSampleReason();

    info.setText (text, juce::dontSendNotification);
}

void NeuroMPCEditor::setSelectedStretch (float ratio, bool allSlices)
{
    const auto sel = waveform.getSelectedSlice();

    if (sel < 0 || sel >= proc.getSlices().size())
        return;

    proc.editSlices ([&] (auto& set)
    {
        for (int i = 0; i < set.size(); ++i)
            if (allSlices || i == sel)
                set.setStretch (i, ratio);
    });

    updateSlicePanel();
}

std::vector<juce::Component*> NeuroMPCEditor::slicePanelComponents()
{
    std::vector<juce::Component*> list { &sliceTitle, &durationInfo, &targetSeconds, &stretch, &halfButton, &doubleButton,
                                         &resetButton, &allButton, &preserveTransients, &pitchInfo, &rootNote, &octaveDown,
                                         &octaveUp, &semitoneInfo, &fineCents, &pitchMode };

    for (auto& b : noteButtons)
        list.push_back (&b);

    return list;
}

std::vector<juce::Component*> NeuroMPCEditor::padPanelComponents()
{
    return { &padTitle, &padName, &padSlice, &padNote, &padChoke, &padGain, &padPitch, &padVelocity, &padLearn,
             &padColour, &padCopy, &padPaste, &padDuplicate, &padClear, &padAutoAssign };
}

std::vector<juce::Component*> NeuroMPCEditor::arpPanelComponents()
{
    return { &arpTitle, &arpActivity, &arpOn, &arpLatch, &arpDirection, &arpRate, &arpRetrigger, &arpGate, &arpSwing,
             &arpChance, &arpOctaves, &arpRepeats, &arpVelocity, &arpSeed, &gesturePad };
}

std::vector<juce::Component*> NeuroMPCEditor::genPanelComponents()
{
    std::vector<juce::Component*> list { &genTitle, &rulesList, &patternLength, &euclidPulses, &euclidRotate, &arpPhrase,
                                         &arpVariation, &arpReturn, &arpAccent, &arpHumanTime, &arpHumanVel, &ruleN, &ruleOffset,
                                         &ruleAmount, &varyPitch, &varyVelocity, &varyRhythm, &euclidButton, &allOnButton,
                                         &addRule, &removeRule, &clearRules, &ruleWhen, &ruleAction, &grammarPresets };

    for (auto& b : stepButtons)
        list.push_back (&b);

    return list;
}

std::vector<juce::Component*> NeuroMPCEditor::seqPanelComponents()
{
    std::vector<juce::Component*> list { &seqGrid, &seqTitle, &seqName, &seqInfo, &seqPatternBox, &seqModeBox, &seqRateBox,
                                         &laneNote, &seqSwing, &stepVelocity, &stepGate, &stepChance, &stepRatchet, &stepMicro,
                                         &stepPitch, &laneLength, &seqDuplicate, &seqClear, &lanePageButton, &seqUndo, &seqRedo,
                                         &seqFill, &stepCondition, &clockIn, &clockOut, &laneOut, &linkPort };

    for (auto& b : stepPageButtons)
        list.push_back (&b);

    return list;
}

std::vector<juce::Component*> NeuroMPCEditor::kitPanelComponents()
{
    std::vector<juce::Component*> list { &separateButton, &timbreMap, &kitTitle, &kitInfo, &chordInfo, &sliceClass, &laneClass, &chordMode, &chordInput,
                                         &hitSensitivity, &chordSplit, &deconstructButton, &retargetButton, &stepToSlice, &stepToTimbre, &stepToPad,
                                         &extractAiButton, &teachKick, &teachSnare, &teachHat, &teachClear, &showStems, &kitToPads, &drumOutputs, &splitStemsButton };

    for (auto& k : classLevels)
        list.push_back (&k);

    return list;
}

std::vector<juce::Component*> NeuroMPCEditor::chordPanelComponents()
{
    return { &chordTitle, &chordsMode, &chordShapeBox, &chordVoicingBox, &chordRenderBox, &chordStrum, &chordUseSlice, &chordNow,
             &chordPadNames, &chordSound, &chordVoiceBoxes[0], &chordVoiceBoxes[1], &chordVoiceBoxes[2], &chordVoiceBoxes[3],
             &nextLabel, &nextChordButtons[0], &nextChordButtons[1], &nextChordButtons[2], &nextChordButtons[3], &moodBox, &progLengthBox,
             &progLibraryOnly, &generateButton, &progToSeqButton, &progressionLabel, &chordMidiOutBox };
}

void NeuroMPCEditor::showProgression()
{
    const auto& p = currentProgression;
    const auto minor = p.minor;
    const auto mask = neuro::scales[(size_t) juce::jlimit (0, (int) neuro::scales.size() - 1,
                                                          (int) proc.apvts.getRawParameterValue (ParamIDs::scale)->load())].mask;
    juce::String numerals, names;
    for (auto d : p.degrees)
    {
        numerals << neuro::ProgressionBrain::numeral (minor, d) << " ";
        names << juce::String (neuro::diatonicChord (d, mask, proc.getEffectiveKeyRoot(), neuro::ChordShape::triad).name()) << " ";
    }
    progressionLabel.setText (numerals.trim() + "   (" + names.trim() + ")   " + juce::String (p.moods) + " - " + juce::String (p.source),
                              juce::dontSendNotification);
}

void NeuroMPCEditor::updateChordPanel()
{
    // The 16 chord pads of the current bank in the current key and shape.
    const auto padMode = (int) proc.apvts.getRawParameterValue (ParamIDs::chords)->load() == 2;
    juce::String grid;

    for (int row = 0; row < 2; ++row)
    {
        grid << (row == 0 ? "Pads 1-8:   " : "Pads 9-16:  ");

        for (int i = 0; i < 8; ++i)
        {
            const auto c = proc.getPadChord (row * 8 + i);
            grid << juce::String (c.name()) << (i == 7 ? "'" : "") << " (" << juce::String (c.numeral()) << ")" << (i < 7 ? "   " : "");
        }

        grid << "\n";
    }

    const auto key = juce::String (neuro::pitchClassName (proc.getEffectiveKeyRoot())) + " "
                     + neuro::scales[(size_t) juce::jlimit (0, (int) neuro::scales.size() - 1,
                                                           (int) proc.apvts.getRawParameterValue (ParamIDs::scale)->load())].name;
    const auto chromatic = (int) proc.apvts.getRawParameterValue (ParamIDs::scale)->load() == 0;
    chordPadNames.setText ("Key " + key + (chromatic ? " (chords from the major scale)" : "") + (padMode ? "   (chord pads on)" : "   (chord pads: choose Chords: chord pads)") + "\n" + grid,
                           juce::dontSendNotification);

    const auto last = proc.getLastChord();
    if (last >= 0)
    {
        const auto shape = (neuro::ChordShape) ((last >> 8) & 0xF);
        const auto mask = neuro::scales[(size_t) juce::jlimit (0, (int) neuro::scales.size() - 1,
                                                              (int) proc.apvts.getRawParameterValue (ParamIDs::scale)->load())].mask;
        const auto c = neuro::diatonicChord ((last >> 4) & 0xF, mask, proc.getEffectiveKeyRoot(), shape);
        chordNow.setText (juce::String (c.name()) + "  " + juce::String (c.numeral()), juce::dontSendNotification);
    }
    else
    {
        chordNow.setText ("-", juce::dontSendNotification);
    }

    const auto& slices = proc.getSlices();
    const auto k = proc.getKeyboardSlice();
    chordSound.setText ("Chord sound: " + (k < slices.size() ? "slice " + juce::String (k + 1) : juce::String ("none")),
                        juce::dontSendNotification);

    // What comes next, from the last chord played (or the tonic).
    {
        const auto mask = neuro::scales[(size_t) juce::jlimit (0, (int) neuro::scales.size() - 1,
                                                              (int) proc.apvts.getRawParameterValue (ParamIDs::scale)->load())].mask;
        const auto next = proc.suggestNextChords (4);
        const auto minor = proc.isSongKeyMinor();
        for (size_t i = 0; i < nextChordButtons.size(); ++i)
        {
            nextChordDegrees[i] = i < next.size() ? next[i].first : -1;
            nextChordButtons[i].setButtonText (i < next.size()
                ? juce::String (neuro::diatonicChord (next[i].first, mask, proc.getEffectiveKeyRoot(), neuro::ChordShape::triad).name()) + " "
                      + neuro::ProgressionBrain::numeral (minor, next[i].first) + "  " + juce::String (juce::roundToInt (next[i].second * 100.0f)) + "%"
                : juce::String ("-"));
        }
        progLibraryOnly.setEnabled (NeuroMPCProcessor::chordLibrarySize() > 0);
    }

    // Timbre-chord slot boxes: grey out slices that don't exist.
    if (slices.size() != shownChordSlices)
    {
        shownChordSlices = slices.size();
        for (auto& box : chordVoiceBoxes)
            for (int i = 1; i <= neuro::numPads; ++i)
                box.setItemEnabled (i + 1, i <= slices.size());
    }
}

std::vector<juce::Component*> NeuroMPCEditor::chopPanelComponents()
{
    return { &chopTitle, &chopInfo, &chopMode, &chopGrid, &chopSensitivity, &chopButton, &chopSnap, &slicesToPads, &chopKitToPads,
             &levelsMode, &repeatPad, &repeatGate, &repeatSwing, &repeatLatch, &jogLeft, &jogRight, &jogStep, &jogZero, &jogMpk,
             &jogInfo, &jogLeftLabel, &jogRightLabel };
}

void NeuroMPCEditor::updateChopPanel()
{
    const auto sel = waveform.getSelectedSlice();
    const auto& slices = proc.getSlices().getSlices();
    auto s = proc.getSample();
    juce::String text;
    text << slices.size() << " slices";

    if (s != nullptr && sel >= 0 && sel < (int) slices.size())
    {
        const auto& sl = slices[(size_t) sel];
        const auto cls = sl.effectiveClass();
        text << "  |  slice " << (sel + 1) << ": " << (cls >= 0 ? neuro::drumClassName ((neuro::DrumClass) cls) : "?")
             << ", " << juce::roundToInt ((double) sl.length() / s->sampleRate * 1000.0) << " ms";
    }

    text << "  |  keys: Del remove, arrows nudge/select, Space play";
    chopInfo.setText (text, juce::dontSendNotification);
    chopGrid.setVisible (activePanel == Panel::chop && chopMode.getSelectedId() == 2);
    chopSensitivity.setVisible (activePanel == Panel::chop && chopMode.getSelectedId() != 2 && chopMode.getSelectedId() != 4);
}

void NeuroMPCEditor::updateKitPanel()
{
    const auto sel = waveform.getSelectedSlice();
    const auto& slices = proc.getSlices().getSlices();
    timbreMap.selected = sel;
    timbreMap.repaint();

    if (sel >= 0 && sel < (int) slices.size())
    {
        const auto& s = slices[(size_t) sel];
        sliceClass.setSelectedId (s.drumClass + 2, juce::dontSendNotification);
        sliceClass.changeItemText (1, s.detectedClass >= 0 ? juce::String ("Class: detected (") + neuro::drumClassName ((neuro::DrumClass) s.detectedClass) + ")"
                                                           : juce::String ("Class: detected (analysing...)"));
    }

    laneClass.setSelectedId (proc.getSeqPattern (proc.getSelectedSeqPattern()).lanes[(size_t) seqGrid.selectedLane].drumClass + 2,
                             juce::dontSendNotification);

    const auto chord = proc.getHeldChord();
    juce::StringArray names;
    for (int pc = 0; pc < 12; ++pc)
        if ((chord >> pc) & 1) names.add (neuro::pitchClassName (pc));
    chordInfo.setText ("Held chord: " + (names.isEmpty() ? juce::String ("none") : names.joinIntoString (" ")), juce::dontSendNotification);
}

std::vector<juce::Component*> NeuroMPCEditor::evolvePanelComponents()
{
    std::vector<juce::Component*> list { &evolveTitle, &mutateTitle, &weaveTitle, &genomeInfo, &evolveScope, &velocityCurve,
                                         &donorPattern, &weaveAccent, &weaveFill, &weavePitch, &xReverse, &xLeft, &xRight, &xDouble,
                                         &xHalve, &xExpand, &xContract, &applyCurve, &applyProfile, &mutateButton, &compareButton,
                                         &combineButton, &evolveUndo, &evolveRedo, &curveDepth, &offbeatChance, &mutIntensity,
                                         &mutPreserve, &mutDensity, &mutPitch, &mutVelocity, &mutTiming, &mutSeed, &weaveAmount,
                                         &weaveEvery };

    for (auto& t : geneToggles)
        list.push_back (&t);

    return list;
}

// Applies an edit to the selected lane or to every active lane of the selected pattern, as one undo step.
void NeuroMPCEditor::forEachScopedLane (const std::function<void (neuro::SeqLane&, int)>& fn, NeuroMPCProcessor::Undo undo)
{
    const auto all = evolveScope.getSelectedId() == 2;
    proc.editSeqPattern (proc.getSelectedSeqPattern(), [&] (auto& pat)
    {
        for (int l = 0; l < neuro::SeqPattern::maxLanes; ++l)
            if (all ? l < pat.numLanes : l == seqGrid.selectedLane)
                fn (pat.lanes[(size_t) l], l);
    }, undo);

    updateEvolvePanel();
}

void NeuroMPCEditor::updateEvolvePanel()
{
    const auto index = proc.getSelectedSeqPattern();
    const auto& lane = proc.getSeqPattern (index).lanes[(size_t) seqGrid.selectedLane];
    genomeInfo.setText ("Pattern " + juce::String (index + 1) + ", lane " + juce::String (seqGrid.selectedLane + 1) + " genome:\n"
                            + juce::String (neuro::pattern::describe (neuro::pattern::extract (lane))),
                        juce::dontSendNotification);
    evolveUndo.setEnabled (proc.canUndoSeqPattern (index));
    evolveRedo.setEnabled (proc.canRedoSeqPattern (index));
    compareButton.setEnabled (compareSnapshot.has_value() && compareIndex == index);
}

void NeuroMPCEditor::editSelectedSeqStep (const std::function<void (neuro::SeqStep&)>& fn)
{
    proc.editSeqPattern (proc.getSelectedSeqPattern(), [this, &fn] (auto& pat)
                         { fn (pat.lanes[(size_t) seqGrid.selectedLane].steps[(size_t) seqGrid.selectedStep]); });
    seqGrid.repaint();
}

void NeuroMPCEditor::updateSeqPanel()
{
    const auto& pat = proc.getSeqPattern (proc.getSelectedSeqPattern());
    const auto& lane = pat.lanes[(size_t) seqGrid.selectedLane];
    const auto& st = lane.steps[(size_t) seqGrid.selectedStep];

    if (! seqName.isBeingEdited())
        seqName.setText (pat.name.empty() ? juce::String ("(unnamed)") : juce::String (pat.name), juce::dontSendNotification);

    for (auto [slider, value] : std::initializer_list<std::pair<juce::Slider*, double>> {
             { &stepVelocity, std::round (st.velocity * 127.0f) }, { &stepGate, std::round (st.gate * 100.0f) },
             { &stepChance, std::round (st.probability * 100.0f) }, { &stepRatchet, st.ratchet },
             { &stepMicro, std::round (st.micro * 100.0f) }, { &stepPitch, st.pitch }, { &laneLength, lane.length } })
        if (! slider->isMouseButtonDown())
            slider->setValue (value, juce::dontSendNotification);

    laneNote.setSelectedId (lane.note + 1, juce::dontSendNotification);
    laneOut.setSelectedId (lane.output == 0 ? 1 : (lane.output == 1 ? 1 : 17) + juce::jlimit (1, 16, lane.midiChannel), juce::dontSendNotification);

    {
        using C = neuro::SeqCondition;
        int id = 1;

        if (st.condition == C::ratio)
        {
            static constexpr int ratios[][2] { { 1, 2 }, { 2, 2 }, { 1, 3 }, { 2, 3 }, { 3, 3 }, { 1, 4 }, { 2, 4 }, { 3, 4 }, { 4, 4 } };
            for (int r = 0; r < 9; ++r)
                if (ratios[r][0] == st.condA && ratios[r][1] == st.condB)
                    id = r + 2;
        }
        else if (st.condition != C::always)
        {
            id = 11 + ((int) st.condition - (int) C::first);
        }

        stepCondition.setSelectedId (id, juce::dontSendNotification);
    }

    seqUndo.setEnabled (proc.canUndoSeqPattern (proc.getSelectedSeqPattern()));
    seqRedo.setEnabled (proc.canRedoSeqPattern (proc.getSelectedSeqPattern()));

    const auto playStep = proc.getSeqPlayStep();
    seqInfo.setText ("Lane " + juce::String (seqGrid.selectedLane + 1) + ", step " + juce::String (seqGrid.selectedStep + 1)
                         + (st.on ? "" : " (off)") + (playStep >= 0 ? "   playing" : "   stopped"),
                     juce::dontSendNotification);
    seqGrid.repaint();
}

void NeuroMPCEditor::updateGenPanel()
{
    const auto& p = proc.getArpProgram();

    for (int i = 0; i < neuro::ArpProgram::maxSteps; ++i)
    {
        const auto& st = p.steps[(size_t) i];
        auto& b = stepButtons[(size_t) i];
        b.setVisible (activePanel == Panel::gen && i < p.length);
        b.setButtonText (! st.on ? juce::String ("-") : (st.accent ? "X" : "x") + (st.ratchet > 1 ? juce::String (st.ratchet) : juce::String()));
        const auto& theme = neuro::ui::themeOf (*this);
        b.setColour (juce::TextButton::buttonColourId, ! st.on ? theme.screenCell : st.accent ? theme.wave : theme.wave.withAlpha (0.45f));
    }

    if (! patternLength.isMouseButtonDown())
        patternLength.setValue (p.length, juce::dontSendNotification);

    juce::String text;

    for (int i = 0; i < p.numRules; ++i)
        text << (i + 1) << ". " << neuro::describe (p.rules[(size_t) i]) << "\n";

    rulesList.setText (p.numRules == 0 ? juce::String ("Arpeggio Grammar: no rules (add one, or pick a preset)") : text,
                       juce::dontSendNotification);
}

void NeuroMPCEditor::showPanel (Panel p)
{
    activePanel = p;
    applySkin (false);

    for (auto* c : slicePanelComponents()) c->setVisible (p == Panel::slice);
    for (auto* c : padPanelComponents())   c->setVisible (p == Panel::pad);
    for (auto* c : arpPanelComponents())   c->setVisible (p == Panel::arp);
    for (auto* c : genPanelComponents())   c->setVisible (p == Panel::gen);
    for (auto* c : seqPanelComponents())   c->setVisible (p == Panel::seq);
    for (auto* c : evolvePanelComponents()) c->setVisible (p == Panel::evolve);
    for (auto* c : kitPanelComponents())    c->setVisible (p == Panel::kit);
    for (auto* c : chopPanelComponents())   c->setVisible (p == Panel::chop);
    for (auto* c : chordPanelComponents())  c->setVisible (p == Panel::chord);

    info.setVisible (p == Panel::slice || p == Panel::pad || p == Panel::arp); // the others use the info area too

    sliceTab.setToggleState (p == Panel::slice, juce::dontSendNotification);
    padTab.setToggleState (p == Panel::pad, juce::dontSendNotification);
    arpTab.setToggleState (p == Panel::arp, juce::dontSendNotification);
    genTab.setToggleState (p == Panel::gen, juce::dontSendNotification);
    seqTab.setToggleState (p == Panel::seq, juce::dontSendNotification);
    evolveTab.setToggleState (p == Panel::evolve, juce::dontSendNotification);
    kitTab.setToggleState (p == Panel::kit, juce::dontSendNotification);
    chopTab.setToggleState (p == Panel::chop, juce::dontSendNotification);
    chordTab.setToggleState (p == Panel::chord, juce::dontSendNotification);
    if (p == Panel::chord) updateChordPanel();
    if (p == Panel::chop) updateChopPanel();

    if (p == Panel::pad) updatePadPanel();
    if (p == Panel::arp) updateArpPanel();
    if (p == Panel::gen) updateGenPanel();
    if (p == Panel::seq) updateSeqPanel();
    if (p == Panel::evolve) updateEvolvePanel();
    if (p == Panel::kit) updateKitPanel();
}

void NeuroMPCEditor::updateArpPanel()
{
    const auto note = proc.getArpLastNote();
    const auto held = proc.getArpHeldCount();
    arpActivity.setText (held > 0 ? juce::String (held) + " held   last: " + juce::MidiMessage::getMidiNoteName (note, true, true, 3)
                                  : juce::String ("no notes held"),
                         juce::dontSendNotification);
}

void NeuroMPCEditor::selectPad (int padIndex)
{
    selectedPad = juce::jlimit (0, neuro::numPads - 1, padIndex);
    const auto sliceId = proc.getPads()[selectedPad].sliceId;

    if (const auto index = proc.getSlices().indexOfId (sliceId); index >= 0 && sliceId > 0)
        waveform.setSelectedSlice (index);

    if (activePanel != Panel::arp)
        showPanel (Panel::pad);

    for (auto& p : pads)
        p->repaint();
}

void NeuroMPCEditor::editSelectedPad (const std::function<void (neuro::PadDefinition&)>& edit)
{
    proc.editPads ([this, &edit] (auto& bank) { edit (bank[selectedPad]); });
}

void NeuroMPCEditor::updatePadPanel()
{
    const auto& bank = proc.getPads();
    const auto& def = bank[selectedPad];
    const auto& sl = proc.getSlices();

    padTitle.setText ("PAD " + juce::String::charToString ((juce::juce_wchar) ('A' + selectedPad / neuro::padsPerBank))
                          + juce::String (selectedPad % neuro::padsPerBank + 1)
                          + (bank.followSlices ? "   following slices" : "   custom map"),
                      juce::dontSendNotification);

    if (! padName.isBeingEdited())
        padName.setText (def.name, juce::dontSendNotification);

    if (shownSliceCount != sl.size())
    {
        shownSliceCount = sl.size();
        padSlice.clear (juce::dontSendNotification);
        padSlice.addItem ("Empty", 1);

        for (int i = 0; i < sl.size(); ++i)
            padSlice.addItem ("Slice " + juce::String (i + 1), i + 2);
    }

    const auto index = def.sliceId > 0 ? sl.indexOfId (def.sliceId) : -1;
    padSlice.setSelectedId (index >= 0 ? index + 2 : 1, juce::dontSendNotification);
    padNote.setSelectedId (def.note + 1, juce::dontSendNotification);
    padChoke.setSelectedId (def.chokeGroup + 1, juce::dontSendNotification);

    if (! padGain.isMouseButtonDown())     padGain.setValue (juce::Decibels::gainToDecibels (def.gain, -48.0f), juce::dontSendNotification);
    if (! padPitch.isMouseButtonDown())    padPitch.setValue (def.pitch, juce::dontSendNotification);
    if (! padVelocity.isMouseButtonDown()) padVelocity.setValue (def.velocitySensitivity, juce::dontSendNotification);

    padLearn.setToggleState (learnBaseline >= 0, juce::dontSendNotification);
    padPaste.setEnabled (copiedPad >= 0 && copiedPad != selectedPad);
}

float NeuroMPCEditor::selectedRoot() const
{
    const auto sel = waveform.getSelectedSlice();

    if (sel < 0 || sel >= proc.getSlices().size())
        return 60.0f;

    const auto& s = proc.getSlices().getSlices()[(size_t) sel];
    const auto* a = proc.getSliceAnalysis (sel);

    if (s.rootNote >= 0.0f)
        return s.rootNote;

    return a != nullptr && a->pitch.status == neuro::PitchEstimate::Status::pitched ? (float) a->pitch.midi : 60.0f;
}

void NeuroMPCEditor::setSelectedPitch (float semitones)
{
    const auto sel = waveform.getSelectedSlice();

    if (sel >= 0 && sel < proc.getSlices().size())
        proc.editSlices ([sel, semitones] (auto& set) { set.setPitch (sel, semitones); });

    updateSlicePanel();
}

void NeuroMPCEditor::updateSlicePanel()
{
    const auto sel = waveform.getSelectedSlice();
    auto sample = proc.getSample();
    const auto valid = sample != nullptr && sel >= 0 && sel < proc.getSlices().size();

    for (auto* c : std::initializer_list<juce::Component*> { &stretch, &halfButton, &doubleButton, &resetButton, &allButton,
                                                             &targetSeconds, &preserveTransients, &rootNote, &octaveDown,
                                                             &octaveUp, &fineCents, &pitchMode })
        c->setEnabled (valid);

    for (auto& b : noteButtons)
        b.setEnabled (valid);

    if (! valid)
    {
        sliceTitle.setText ("Select a slice", juce::dontSendNotification);
        durationInfo.setText ({}, juce::dontSendNotification);
        pitchInfo.setText ({}, juce::dontSendNotification);
        semitoneInfo.setText ({}, juce::dontSendNotification);
        return;
    }

    const auto& slice = proc.getSlices().getSlices()[(size_t) sel];
    const auto original = (double) slice.length() / sample->sampleRate;
    const auto status = proc.getStretchStatus (sel);

    sliceTitle.setText ("SLICE " + juce::String (sel + 1) + "  (pad " + juce::String (sel + 1) + ")", juce::dontSendNotification);
    stretch.setValue (slice.timeStretchRatio, juce::dontSendNotification);
    preserveTransients.setToggleState (slice.preserveTransients, juce::dontSendNotification);
    rootNote.setSelectedId (slice.rootNote < 0.0f ? 1 : juce::roundToInt (slice.rootNote) + 2, juce::dontSendNotification);

    // 12-note selector shows the pitch class the slice's root is shifted to.
    const auto target = ((juce::roundToInt (selectedRoot() + slice.pitchSemitones) % 12) + 12) % 12;

    for (int pc = 0; pc < 12; ++pc)
        noteButtons[(size_t) pc].setToggleState (pc == target, juce::dontSendNotification);

    const auto semis = juce::roundToInt (slice.pitchSemitones);
    semitoneInfo.setText ((semis >= 0 ? "+" : "") + juce::String (semis) + " st", juce::dontSendNotification);

    if (! fineCents.isMouseButtonDown())
        fineCents.setValue (juce::roundToInt ((slice.pitchSemitones - (float) semis) * 100.0f), juce::dontSendNotification);

    pitchMode.setSelectedId (slice.pitchMode == neuro::PitchMode::keepLength ? 2 : 1, juce::dontSendNotification);

    const auto* analysis = proc.getSliceAnalysis (sel);
    auto pitchText = "Pitch: " + (analysis != nullptr ? describePitch (analysis->pitch) : juce::String ("analysing..."));

    if (analysis != nullptr && analysis->chord.status != neuro::ChordEstimate::Status::none)
        pitchText << "  |  Chord: " << analysis->chord.name() << (analysis->chord.status == neuro::ChordEstimate::Status::chord ? "" : "?");

    if (analysis != nullptr && analysis->key.status == neuro::KeyEstimate::Status::key)
        pitchText << "  |  Key: " << neuro::pitchClassName (analysis->key.candidates[0].tonic) << (analysis->key.candidates[0].minor ? "m" : "");

    pitchInfo.setText (pitchText, juce::dontSendNotification);
    durationInfo.setText (juce::String (original, 3) + " s  ->  " + juce::String (original * slice.timeStretchRatio, 3) + " s   "
                              + (status == NeuroMPCProcessor::StretchStatus::rendering ? "rendering..."
                                 : status == NeuroMPCProcessor::StretchStatus::ready ? "rendered" : "original"),
                          juce::dontSendNotification);

    if (! targetSeconds.isBeingEdited())
        targetSeconds.setText (juce::String (original * slice.timeStretchRatio, 3), juce::dontSendNotification);
}

// AI extraction / model download: button text and status follow the processor; a finished extraction is loaded and
// separated here (message thread).
void NeuroMPCEditor::updateAiStatus()
{
    using S = NeuroMPCProcessor::AiState;
    const auto state = proc.getAiState();
    const auto busy = state == S::downloading || state == S::extracting;

    if (state == S::ready)
    {
        if (proc.isSplittingStems())
            proc.finishSplitStems();
        else if (const auto file = proc.finishExtractDrums(); file.existsAsFile())
            separateButton.onClick();
        return;
    }

    if (busy)
        kitInfo.setText (proc.getAiMessage() + " " + juce::String (juce::roundToInt (proc.getAiProgress() * 100.0f)) + "%", juce::dontSendNotification);
    else if ((int) state != shownAiState)
        kitInfo.setText (proc.getAiMessage(), juce::dontSendNotification);

    const auto stems = proc.isSplittingStems();
    extractAiButton.setButtonText (! stems && state == S::extracting ? "Cancel AI" : ! stems && state == S::downloading ? "Downloading..."
                                   : NeuroMPCProcessor::isDrumModelInstalled() ? "Extract drums (AI)" : "Get AI model");
    splitStemsButton.setButtonText (stems && state == S::extracting ? "Cancel AI" : stems && state == S::downloading ? "Downloading..."
                                    : NeuroMPCProcessor::isStemModelInstalled() ? "Split stems (AI)" : "Get stem model");
    shownAiState = (int) state;
}

void NeuroMPCEditor::setRepeat (bool on)
{
    auto* p = proc.apvts.getParameter (ParamIDs::noteRepeat);
    p->beginChangeGesture();
    p->setValueNotifyingHost (on ? 1.0f : 0.0f);
    p->endChangeGesture();
}

// Jog chop: move the selected slice's start (side 0) or end (side 1) by delta knob steps.
void NeuroMPCEditor::jogMarker (int side, double delta)
{
    const auto s = proc.getSample();
    const auto& set = proc.getSlices();

    if (s == nullptr || set.size() == 0 || delta == 0.0)
        return;

    auto sel = juce::jlimit (0, set.size() - 1, waveform.getSelectedSlice());
    const auto rate = s->sampleRate;
    const double steps[] { 1.0, rate * 0.0001, rate * 0.001, rate * 0.01, 0.0 };
    auto step = steps[(size_t) juce::jlimit (0, 4, jogStep.getSelectedId() - 1)];
    if (step <= 0.0) step = juce::jmax (1.0, (double) set.getTotalLength() / 4000.0); // follow zoom: set below
    const auto move = (int64_t) std::llround (delta * juce::jmax (1.0, step));
    const auto& slice = set.getSlices()[(size_t) sel];
    auto target = (side == 0 ? slice.startSample : slice.endSample) + move;

    // Nearest zero crossing (channel 0) within +-2 ms, so the chop doesn't click.
    auto snap = [&] (int64_t pos)
    {
        if (! jogZero.getToggleState()) return pos;
        const auto* x = s->buffer.getReadPointer (0);
        const auto n = (int64_t) s->buffer.getNumSamples();
        const auto reach = (int64_t) (rate * 0.002);
        for (int64_t d = 0; d <= reach; ++d)
            for (const auto p : { pos + d, pos - d })
                if (p > 0 && p < n && (x[p - 1] <= 0.0f) != (x[p] <= 0.0f))
                    return p;
        return pos;
    };
    target = snap (target);

    if (side == 0 && sel == 0)
    {
        // The first slice starts at 0: jogging its start forward cuts the head off into its own slice.
        const auto before = set.size();
        target = std::max<int64_t> (target, neuro::SliceSet::minSliceLength); // the first step always cuts
        if (move > 0)
            proc.editSlices ([&] (auto& e) { e.split (target); });
        if (proc.getSlices().size() > before)
            sel = 1;
    }
    else if (side == 0)
    {
        proc.editSlices ([&] (auto& e) { e.moveStart (sel, target); });
    }
    else if (sel + 1 < set.size())
    {
        proc.editSlices ([&] (auto& e) { e.moveStart (sel + 1, target); });
    }
    else if (move < 0)
    {
        target = std::min<int64_t> (target, set.getTotalLength() - neuro::SliceSet::minSliceLength);
        proc.editSlices ([&] (auto& e) { e.split (target); }); // the last slice: cut the tail off
    }

    waveform.setSelectedSlice (sel);
    const auto& now = proc.getSlices().getSlices()[(size_t) juce::jlimit (0, proc.getSlices().size() - 1, sel)];
    const auto marker = side == 0 ? now.startSample : now.endSample;
    waveform.focusOn (marker, (int64_t) juce::jmax (rate * 0.02, step * 300.0)); // ~300 knob steps across the view
    jogInfo.setText (juce::String ("Slice ") + juce::String (sel + 1) + (side == 0 ? "  start " : "  end ")
                         + juce::String ((double) marker / rate, 5) + " s  (" + juce::String (marker) + ")\nlength "
                         + juce::String ((double) (now.endSample - now.startSample) / rate * 1000.0, 1) + " ms",
                     juce::dontSendNotification);
    jogAuditionAt = juce::Time::getMillisecondCounterHiRes() + 180.0; // hear it once the knob rests
}

void NeuroMPCEditor::timerCallback()
{
    updateSampleBpm();

    if (jogAuditionAt > 0.0 && juce::Time::getMillisecondCounterHiRes() >= jogAuditionAt)
    {
        jogAuditionAt = 0.0;
        if (const auto sel = waveform.getSelectedSlice(); sel >= 0)
        {
            if (jogAuditionTag >= 0)
                proc.stopAudition (jogAuditionTag);
            jogAuditionTag = proc.startSliceAudition (sel);
        }
    }

    // Edge lights: 15 fps, repainting only the margin, which no control overlaps.
    if (++edgeTick % 2 == 0)
    {
        const auto& theme = skinLook.theme();
        edgePhase = std::fmod (edgePhase + (theme.disco ? 0.03f : 0.008f), 1.0f);
        edgeFlash *= 0.8f;
        const auto b = getLocalBounds();
        repaint (b.withHeight (10));
        repaint (b.withTop (b.getBottom() - 10));
        repaint (b.withWidth (10));
        repaint (b.withLeft (b.getRight() - 10));
    }

    repeatHold.setToggleState (proc.apvts.getRawParameterValue (ParamIDs::noteRepeat)->load() > 0.5f, juce::dontSendNotification);

    updateAiStatus();

    if (shownSampleVersion != proc.getSampleVersion())
    {
        shownSampleVersion = proc.getSampleVersion();
        waveform.sampleChanged();
    }

    relinkButton.setVisible (proc.getMissingSamplePath().isNotEmpty());

    // Pad bank can change from MIDI/automation: follow the parameter.
    if (const auto bank = juce::jlimit (0, neuro::numBanks - 1, (int) proc.apvts.getRawParameterValue (ParamIDs::padBank)->load());
        bank != currentBank)
    {
        currentBank = bank;
        bankButtons[(size_t) bank].setToggleState (true, juce::dontSendNotification);
        selectPad (bank * neuro::padsPerBank + selectedPad % neuro::padsPerBank);
    }

    if (learnOverlay.isVisible())
        learnOverlay.repaint();

    if (learnOverlay.isVisible() && proc.getPadLayoutLearnProgress() < 0 && ! midiLearnButton.getToggleState())
        setMidiLearnMode (false);

    // MIDI learn: the first note-on after Learn was pressed becomes the pad's note.
    if (learnBaseline >= 0 && proc.getMidiNoteCount() != learnBaseline)
    {
        const auto note = proc.getLastMidiNote();
        learnBaseline = -1;
        editSelectedPad ([note] (auto& d) { d.note = note; });
    }

    const auto playhead = proc.getPlayhead();
    const auto playing = playhead >= 0 ? proc.getSlices().indexAt (playhead) : -1;
    const auto playingId = playing >= 0 ? proc.getSlices().getSlices()[(size_t) playing].id : 0;

    for (auto& pad : pads)
    {
        pad->lit = ! proc.isKeyboardMode() && playingId > 0 && proc.getPads()[pad->padIndex()].sliceId == playingId;
        pad->repaint();
    }

    if (activePanel == Panel::pad) updatePadPanel();
    if (activePanel == Panel::arp) updateArpPanel();
    if (activePanel == Panel::arp) gesturePad.repaint();
    if (activePanel == Panel::seq) updateSeqPanel();
    if (activePanel == Panel::evolve) updateEvolvePanel();
    if (activePanel == Panel::kit) updateKitPanel();
    if (activePanel == Panel::chord) updateChordPanel();

    updateInfo();
    updateSlicePanel();
    waveform.repaint();
}

void NeuroMPCEditor::paint (juce::Graphics& g)
{
    const auto& t = skinLook.theme();
    const auto pixelScale = g.getInternalContext().getPhysicalPixelScaleFactor();

    if (bodyCache.isNull() || bodyCacheTheme != skinLook.getThemeIndex() || ! juce::approximatelyEqual (bodyCacheScale, pixelScale))
    {
        bodyCache = juce::Image (juce::Image::RGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * pixelScale)),
                                 juce::jmax (1, juce::roundToInt ((float) getHeight() * pixelScale)), true);
        juce::Graphics bodyGraphics (bodyCache);
        bodyGraphics.addTransform (juce::AffineTransform::scale (pixelScale));
        paintBody (bodyGraphics);
        bodyCacheTheme = skinLook.getThemeIndex();
        bodyCacheScale = pixelScale;
    }

    g.drawImage (bodyCache, getLocalBounds().toFloat());

    paintEdgeLights (g);

    if (! t.metal)
    {
        g.setColour (t.glow.withAlpha (0.35f));
        g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
        g.drawFittedText ("NEURO SAMPLER SUITE", titleArea.translated (0, 1), juce::Justification::centredRight, 1, 0.7f);
    }

    g.setColour (t.metal ? t.onText : t.accent);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawFittedText ("NEURO SAMPLER SUITE", titleArea, juce::Justification::centredRight, 1, 0.7f);
}

// The instrument body: chassis rim, recessed screen bezel, sunken pad well and raised faceplates behind the controls.
// NEON 2K5: charcoal plates on hex screws, yellow light leaking from the seams, an underlit pad well. 3842: chamfered
// glass slabs floating on magenta seams, calibration ticks around the screen. GOLD: engraved plates, domed screws, black glass.
void NeuroMPCEditor::paintBody (juce::Graphics& g)
{
    const auto& t = skinLook.theme();
    const auto black = juce::Colour (0xff000000), white = juce::Colour (0xffffffff);
    const auto bounds = getLocalBounds().toFloat();

    g.setGradientFill (juce::ColourGradient::vertical (t.bgTop, 0.0f, t.bgBottom, bounds.getHeight()));
    g.fillAll();

    if (t.hairline) // machined hairline lattice
    {
        g.setColour (t.glow.withAlpha (0.035f));
        for (int x = 0; x < getWidth(); x += 24) g.drawVerticalLine (x, 0.0f, bounds.getHeight());
        for (int y = 0; y < getHeight(); y += 24) g.drawHorizontalLine (y, 0.0f, bounds.getWidth());
    }

    if (t.metal) // brushed grain
    {
        juce::Random grain (7);
        g.setColour (white.withAlpha (0.05f));
        for (int y = 0; y < getHeight(); y += 2) g.drawHorizontalLine (y, 0.0f, bounds.getWidth() * (0.6f + 0.4f * grain.nextFloat()));
    }

    // Chassis rim: light catching the top-left, shade bottom-right.
    g.setGradientFill (juce::ColourGradient (white.withAlpha (t.metal ? 0.6f : 0.14f), 0.0f, 0.0f,
                                             black.withAlpha (t.metal ? 0.5f : 0.7f), bounds.getRight(), bounds.getBottom(), false));
    g.drawRoundedRectangle (bounds.reduced (1.5f), 8.0f, 3.0f);

    auto shapeOf = [&] (juce::Rectangle<float> r, float radius)
    {
        juce::Path p;

        if (t.hairline) // chamfered corners
        {
            const auto c = juce::jmin (10.0f, r.getHeight() * 0.25f);
            p.startNewSubPath (r.getX() + c, r.getY());
            p.lineTo (r.getRight() - c, r.getY());
            p.lineTo (r.getRight(), r.getY() + c);
            p.lineTo (r.getRight(), r.getBottom() - c);
            p.lineTo (r.getRight() - c, r.getBottom());
            p.lineTo (r.getX() + c, r.getBottom());
            p.lineTo (r.getX(), r.getBottom() - c);
            p.lineTo (r.getX(), r.getY() + c);
            p.closeSubPath();
        }
        else
        {
            p.addRoundedRectangle (r, radius);
        }

        return p;
    };

    auto screw = [&] (juce::Point<float> c)
    {
        constexpr float r = 3.2f;
        const auto head = juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c);
        g.setGradientFill (juce::ColourGradient (t.metal ? juce::Colour (0xfffff6cc) : juce::Colour (0xff9a94a8), head.getX(), head.getY(),
                                                 t.metal ? juce::Colour (0xff8a6418) : juce::Colour (0xff221e2b), head.getRight(), head.getBottom(), false));
        g.fillEllipse (head);
        g.setColour (black.withAlpha (0.65f));

        if (t.metal) // domed slot head
        {
            g.drawLine (c.x - r * 0.65f, c.y + r * 0.35f, c.x + r * 0.65f, c.y - r * 0.35f, 0.9f);
        }
        else // hex socket
        {
            juce::Path hex;
            hex.addPolygon (c, 6, 1.5f);
            g.fillPath (hex);
        }
    };

    auto raised = [&] (juce::Rectangle<int> area, float growX, float growY, bool screws)
    {
        if (area.isEmpty())
            return;

        const auto r = area.toFloat().expanded (growX, growY);
        const auto radius = t.radius + 3.0f;
        const auto shape = shapeOf (r, radius);

        if (t.disco)
            neuro::ui::NeuroLookAndFeel::glowAround (g, r, radius, t.accent, 0.5f, 4);

        juce::DropShadow (black.withAlpha (t.hairline ? 0.85f : t.metal ? 0.35f : 0.6f), t.hairline ? 16 : 6,
                          { 0, t.hairline ? 7 : 2 }).drawForPath (g, shape);

        if (t.hairline)    g.setGradientFill (juce::ColourGradient::vertical (t.surfaceHi.withAlpha (0.75f), r.getY(), t.surface.withAlpha (0.55f), r.getBottom()));
        else if (t.metal)  g.setGradientFill (juce::ColourGradient::vertical (t.surfaceHi, r.getY(), t.surface, r.getBottom()));
        else               g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff2c2438), r.getY(), juce::Colour (0xff15111d), r.getBottom()));
        g.fillPath (shape);

        if (t.hairline) // magenta seam, ice-white specular top edge
        {
            g.setColour (t.accent.withAlpha (0.85f));
            g.strokePath (shape, juce::PathStrokeType (1.0f));
            g.setColour (t.glow.withAlpha (0.55f));
            g.drawLine (r.getX() + 12.0f, r.getY() + 1.5f, r.getRight() - 12.0f, r.getY() + 1.5f, 0.8f);
        }
        else if (t.metal) // engraved border: dark cut with a lit lower lip
        {
            const auto inner = r.reduced (5.0f);
            g.setColour (juce::Colour (0xff5a3f0c).withAlpha (0.55f));
            g.drawRoundedRectangle (inner, radius - 2.0f, 1.0f);
            g.setColour (white.withAlpha (0.55f));
            g.drawRoundedRectangle (inner.translated (0.0f, 1.0f), radius - 2.0f, 0.8f);
        }
        else // bevel
        {
            g.setColour (white.withAlpha (0.13f));
            g.drawLine (r.getX() + radius, r.getY() + 0.5f, r.getRight() - radius, r.getY() + 0.5f, 1.0f);
            g.setColour (black.withAlpha (0.6f));
            g.drawLine (r.getX() + radius, r.getBottom() - 0.5f, r.getRight() - radius, r.getBottom() - 0.5f, 1.0f);
        }

        if (screws && ! t.hairline)
            for (auto c : { r.getTopLeft() + juce::Point<float> (4.5f, 4.5f), r.getTopRight() + juce::Point<float> (-4.5f, 4.5f),
                            r.getBottomLeft() + juce::Point<float> (4.5f, -4.5f), r.getBottomRight() + juce::Point<float> (-4.5f, -4.5f) })
                screw (c);
    };

    auto recessed = [&] (juce::Rectangle<int> area, float growX, float growY, bool underlit)
    {
        if (area.isEmpty())
            return;

        const auto r = area.toFloat().expanded (growX, growY);
        const auto radius = t.radius + 2.0f;
        const auto shape = shapeOf (r, radius);

        // Outer lip, then the dark cavity with light falling in from the top.
        g.setColour (t.metal ? t.surfaceHi : t.hairline ? t.accent.withAlpha (0.8f) : white.withAlpha (0.1f));
        g.strokePath (shapeOf (r.expanded (1.0f), radius + 1.0f), juce::PathStrokeType (t.metal ? 2.0f : 1.0f));
        g.setColour (t.metal ? juce::Colour (0xff120c02) : t.hairline ? juce::Colour (0xff04030a) : juce::Colour (0xff07050c));
        g.fillPath (shape);

        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (shape);

        if (underlit) // light rising from under the pads
        {
            g.setGradientFill (juce::ColourGradient (t.accent.withAlpha (0.22f), r.getCentreX(), r.getCentreY(),
                                                     t.accent.withAlpha (0.0f), r.getX(), r.getY(), true));
            g.fillRect (r);
        }

        g.setGradientFill (juce::ColourGradient::vertical (black.withAlpha (0.75f), r.getY(), black.withAlpha (0.0f), r.getY() + 9.0f));
        g.fillRect (r.withHeight (9.0f));
        g.setColour (white.withAlpha (t.metal ? 0.35f : 0.08f));
        g.drawLine (r.getX() + radius, r.getBottom() - 0.8f, r.getRight() - radius, r.getBottom() - 0.8f, 1.0f);
    };

    raised (topDeck, 6.0f, 2.0f, true);
    raised (controlDeck, 6.0f, 2.0f, true);
    raised (panelDeck, 6.0f, 2.0f, true);

    const auto screen = waveform.getBounds();
    recessed (screen, 4.0f, 4.0f, false);
    recessed (padWell, 5.0f, 3.0f, t.disco);

    // Speaker grille under the pads, with the model badge.
    if (grille.getHeight() > 40)
    {
        auto area = grille.toFloat().reduced (8.0f, 0.0f);
        const auto badge = area.removeFromBottom (18.0f);
        area.removeFromBottom (6.0f);

        if (t.hairline) // perforated dot matrix
        {
            g.setColour (t.glow.withAlpha (0.22f));
            for (auto y = area.getY() + 3.0f; y < area.getBottom() - 3.0f; y += 7.0f)
                for (auto x = area.getX() + 3.0f + (std::fmod (y - area.getY(), 14.0f) > 6.0f ? 3.5f : 0.0f); x < area.getRight() - 3.0f; x += 7.0f)
                    g.fillEllipse (x - 1.2f, y - 1.2f, 2.4f, 2.4f);
        }
        else // vent slots, lit from inside on NEON
        {
            for (auto y = area.getY() + 2.0f; y + 5.0f < area.getBottom(); y += 10.0f)
            {
                const auto slot = juce::Rectangle<float> (area.getX() + 6.0f, y, area.getWidth() - 12.0f, 4.0f);
                g.setColour (t.metal ? juce::Colour (0xff3a2a08) : black);
                g.fillRoundedRectangle (slot, 2.0f);
                g.setColour (t.disco ? t.accent.withAlpha (0.35f) : white.withAlpha (t.metal ? 0.45f : 0.08f));
                g.drawLine (slot.getX() + 2.0f, slot.getBottom() + 0.5f, slot.getRight() - 2.0f, slot.getBottom() + 0.5f, t.disco ? 1.2f : 0.8f);
            }
        }

        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        if (t.metal) // engraved
        {
            g.setColour (white.withAlpha (0.55f));
            g.drawText ("NSS-1  SAMPLER", badge.translated (0.0f, 1.0f), juce::Justification::centred);
            g.setColour (juce::Colour (0xff5a3f0c));
        }
        else
        {
            g.setColour (t.disco ? t.accent : t.accent.withAlpha (0.9f));
        }
        g.drawText ("NSS-1  SAMPLER", badge, juce::Justification::centred);
    }

    if (t.hairline) // calibration ticks along the screen bezel
    {
        const auto r = screen.toFloat().expanded (4.0f);
        g.setColour (t.glow.withAlpha (0.45f));

        for (int i = 0; r.getX() + 14.0f + (float) i * 12.0f < r.getRight() - 14.0f; ++i)
        {
            const auto x = r.getX() + 14.0f + (float) i * 12.0f;
            const auto len = i % 5 == 0 ? 3.0f : 1.5f;
            g.drawLine (x, r.getY() + 0.5f, x, r.getY() + 0.5f + len, 0.8f);
            g.drawLine (x, r.getBottom() - 0.5f, x, r.getBottom() - 0.5f - len, 0.8f);
        }
    }
}

// Light lining the board and spilling inwards, in the 10 px margin around everything. NEON: chasing disco lights.
// 3842: slow breath, a hairline with bright corner brackets. GOLD: a glint travelling around the frame.
void NeuroMPCEditor::paintEdgeLights (juce::Graphics& g)
{
    const auto& t = skinLook.theme();
    const auto w = (float) getWidth(), h = (float) getHeight();
    const auto perimeter = 2.0f * (w + h);
    const auto boost = 1.0f + edgeFlash * 1.5f;
    constexpr int depth = 9;

    for (int d = 0; d < depth; ++d)
    {
        const auto inset = (float) d;
        const auto fade = std::pow (1.0f - (float) d / (float) depth, 2.0f);
        const auto x0 = inset, y0 = inset, x1 = w - inset - 1.0f, y1 = h - inset - 1.0f;

        auto colourAt = [&] (float along)
        {
            const auto wave = 0.5f + 0.5f * std::sin (juce::MathConstants<float>::twoPi * (along / perimeter * (t.disco ? 14.0f : 1.0f) - edgePhase));
            if (t.disco)    return t.glow.interpolatedWith (t.glow2, wave * wave).withAlpha (juce::jlimit (0.0f, 1.0f, fade * 0.9f * boost));
            if (t.metal)    return t.onText.interpolatedWith (t.glow2, std::pow (wave, 12.0f)).withAlpha (juce::jlimit (0.0f, 1.0f, fade * (0.3f + 0.7f * std::pow (wave, 12.0f)) * boost));
            const auto breath = 0.6f + 0.4f * std::sin (juce::MathConstants<float>::twoPi * edgePhase);
            return t.glow2.interpolatedWith (t.glow, wave).withAlpha (juce::jlimit (0.0f, 1.0f, fade * 0.8f * breath * boost));
        };

        constexpr float step = 24.0f;
        for (float a = 0.0f; a < w; a += step)        { g.setColour (colourAt (a));              g.drawLine (x0 + juce::jmin (a, x1 - x0), y0, x0 + juce::jmin (a + step, x1 - x0), y0, 1.0f); }
        for (float a = 0.0f; a < h; a += step)        { g.setColour (colourAt (w + a));          g.drawLine (x1, y0 + juce::jmin (a, y1 - y0), x1, y0 + juce::jmin (a + step, y1 - y0), 1.0f); }
        for (float a = 0.0f; a < w; a += step)        { g.setColour (colourAt (w + h + a));      g.drawLine (x1 - juce::jmin (a, x1 - x0), y1, x1 - juce::jmin (a + step, x1 - x0), y1, 1.0f); }
        for (float a = 0.0f; a < h; a += step)        { g.setColour (colourAt (w + h + w + a));  g.drawLine (x0, y1 - juce::jmin (a, y1 - y0), x0, y1 - juce::jmin (a + step, y1 - y0), 1.0f); }
    }

    if (t.hairline) // corner brackets
    {
        g.setColour (t.glow);
        constexpr float n = 26.0f, m = 2.0f;
        for (auto [cx, cy, sx, sy] : std::initializer_list<std::array<float, 4>> { { m, m, 1.f, 1.f }, { w - m, m, -1.f, 1.f }, { m, h - m, 1.f, -1.f }, { w - m, h - m, -1.f, -1.f } })
        {
            g.drawLine (cx, cy, cx + sx * n, cy, 1.5f);
            g.drawLine (cx, cy, cx, cy + sy * n, 1.5f);
        }
    }
}

// Picks the skin: fixed by the Skin box, or by mode (sampling = NEON 2K5, sequencing = 3842, pads = GOLD).
void NeuroMPCEditor::applySkin (bool flash)
{
    const auto index = proc.uiSkin > 0 ? proc.uiSkin - 1
                     : activePanel == Panel::pad ? 2
                     : activePanel == Panel::seq || activePanel == Panel::arp || activePanel == Panel::gen || activePanel == Panel::evolve ? 1 : 0;

    if (index == skinLook.getThemeIndex() && ! flash)
        return;

    const auto changed = index != skinLook.getThemeIndex();
    skinLook.setTheme (index);
    const auto& t = skinLook.theme();
    info.setColour (juce::Label::textColourId, t.text);
    for (auto* label : { &genomeInfo, &rulesList })
    {
        label->setColour (juce::Label::backgroundColourId, t.screen);
        label->setColour (juce::Label::textColourId, t.screenText);
    }
    if (changed || flash) edgeFlash = 1.0f;
    sendLookAndFeelChange();
    repaint();
}

void NeuroMPCEditor::resized()
{
    learnOverlay.setBounds (getLocalBounds());
    bodyCache = {};

    auto area = getLocalBounds().reduced (10);
    auto top = area.removeFromTop (34);
    topDeck = top;

    for (auto* b : { &loadButton, &libraryButton, &autoButton })
    {
        b->setBounds (top.removeFromLeft (b == &autoButton ? 84 : 64));
        top.removeFromLeft (6);
    }

    sensitivity.setBounds (top.removeFromLeft (84));
    top.removeFromLeft (12);
    gridDivisions.setBounds (top.removeFromLeft (110));
    top.removeFromLeft (6);
    gridButton.setBounds (top.removeFromLeft (60));
    top.removeFromLeft (6);
    clearButton.setBounds (top.removeFromLeft (60));
    top.removeFromLeft (12);
    playMode.setBounds (top.removeFromLeft (100));
    top.removeFromLeft (6);
    keyMode.setBounds (top.removeFromLeft (80));
    top.removeFromLeft (12);
    presetBox.setBounds (top.removeFromLeft (140));
    top.removeFromLeft (4);
    savePresetButton.setBounds (top.removeFromLeft (48));
    top.removeFromLeft (6);
    relinkButton.setBounds (top.removeFromLeft (76));
    top.removeFromLeft (12);
    midiLearnButton.setBounds (top.removeFromLeft (84));
    top.removeFromLeft (4);
    midiMenuButton.setBounds (top.removeFromLeft (48));

    area.removeFromTop (8);
    auto bottom = area.removeFromBottom (juce::jmin (460, area.getHeight() * 3 / 5));
    waveform.setBounds (area.withTrimmedBottom (8));
    libraryPanel.setBounds (waveform.getBounds());

    // Bank selector (A-H) over the pads, Note Repeat under them; bottom row = pad 1 as on MPC hardware.
    auto padColumn = bottom.removeFromLeft (juce::jmin (300, bottom.getHeight() - 56));
    auto bankRow = padColumn.removeFromTop (22);
    const auto bankWidth = bankRow.getWidth() / neuro::numBanks;

    for (auto& b : bankButtons)
        b.setBounds (bankRow.removeFromLeft (bankWidth).reduced (2, 0));

    padColumn.removeFromTop (4);
    auto padArea = padColumn.removeFromTop (padColumn.getWidth()).toFloat();
    const auto cell = padArea.getWidth() / 4.0f;
    padWell = padArea.toNearestInt();

    // Note Repeat under the pads.
    padColumn.removeFromTop (8);
    auto repeatRow = padColumn.removeFromTop (22);
    repeatHold.setBounds (repeatRow.removeFromLeft (80).reduced (2, 0));
    repeatLock.setBounds (repeatRow.removeFromLeft (56));
    repeatRate.setBounds (repeatRow.removeFromLeft (80));
    grille = padColumn.withTrimmedTop (8);

    for (int i = 0; i < numPads; ++i)
        pads[(size_t) i]->setBounds (juce::Rectangle<float> (padArea.getX() + (float) (i % 4) * cell,
                                                             padArea.getBottom() - (float) (i / 4 + 1) * cell, cell, cell)
                                         .toNearestInt());

    bottom.removeFromLeft (16);

    // Global knobs (labels sit above), then global pitch/LFO selectors.
    const auto deckTop = bottom.getY();
    bottom.removeFromTop (16);
    auto knobs = bottom.removeFromTop (76);

    for (auto* k : { &gain, &attack, &release, &transpose, &fineTune, &bendRange, &lfoDepth, &lfoRate, &lfoPhase })
        k->setBounds (knobs.removeFromLeft (juce::jmin (84, bottom.getWidth() / 9)));

    bottom.removeFromTop (6);
    auto selectors = bottom.removeFromTop (24);
    controlDeck = { bottom.getX(), deckTop, bottom.getWidth(), selectors.getBottom() - deckTop };

    for (auto [box, width] : std::initializer_list<std::pair<juce::Component*, int>> { { &scaleRoot, 60 }, { &scale, 130 }, { &playKey, 116 },
                                                                                        { &keyMenu, 60 }, { &lfoShape, 100 }, { &lfoSync, 80 },
                                                                                        { &tempoLock, 110 }, { &sampleBpm, 80 } })
    {
        box->setBounds (selectors.removeFromLeft (width));
        selectors.removeFromLeft (6);
    }

    // Tabs: selected slice / selected pad share one panel area.
    bottom.removeFromTop (8);
    panelDeck = bottom;
    auto tabs = bottom.removeFromTop (24);
    sliceTab.setBounds (tabs.removeFromLeft (64));
    padTab.setBounds (tabs.removeFromLeft (56));
    arpTab.setBounds (tabs.removeFromLeft (56));
    genTab.setBounds (tabs.removeFromLeft (56));
    seqTab.setBounds (tabs.removeFromLeft (56));
    evolveTab.setBounds (tabs.removeFromLeft (76));
    kitTab.setBounds (tabs.removeFromLeft (60));
    chopTab.setBounds (tabs.removeFromLeft (64));
    chordTab.setBounds (tabs.removeFromLeft (70));
    skinBox.setBounds (tabs.removeFromRight (104));
    tabs.removeFromRight (6);
    titleArea = tabs;
    bottom.removeFromTop (6);
    const auto panelArea = bottom.removeFromTop (142);

    auto pp = panelArea;
    auto padRow0 = pp.removeFromTop (22);
    padTitle.setBounds (padRow0.removeFromLeft (260));
    padName.setBounds (padRow0.removeFromLeft (160));
    pp.removeFromTop (6);
    auto padRow1 = pp.removeFromTop (26);

    for (auto [c, w] : std::initializer_list<std::pair<juce::Component*, int>> { { &padSlice, 110 }, { &padNote, 100 }, { &padLearn, 56 },
                                                                                 { &padChoke, 100 }, { &padColour, 64 } })
    {
        c->setBounds (padRow1.removeFromLeft (w));
        padRow1.removeFromLeft (6);
    }

    pp.removeFromTop (6);
    auto padRow2 = pp.removeFromTop (26);
    const auto sliderWidth = (padRow2.getWidth() - 3 * 40) / 3;

    for (auto* sld : { &padGain, &padPitch, &padVelocity })
    {
        padRow2.removeFromLeft (40); // attached label
        sld->setBounds (padRow2.removeFromLeft (sliderWidth));
    }

    pp.removeFromTop (8);
    auto padRow3 = pp.removeFromTop (26);

    for (auto* b : { &padCopy, &padPaste, &padDuplicate, &padClear, &padAutoAssign })
    {
        b->setBounds (padRow3.removeFromLeft (b == &padAutoAssign ? 96 : 76));
        padRow3.removeFromLeft (6);
    }

    // Generative panel: the panel area plus the info area below it.
    {
        auto gp = panelArea.withBottom (bottom.getBottom());
        auto rowOf = [&gp] (int gap = 6) { gp.removeFromTop (gap); return gp.removeFromTop (24); };
        auto r0 = gp.removeFromTop (24);
        genTitle.setBounds (r0.removeFromLeft (76));

        for (auto& b : stepButtons)
            b.setBounds (r0.removeFromLeft (28).reduced (1, 0));

        r0.removeFromLeft (56);
        patternLength.setBounds (r0.removeFromLeft (juce::jmax (80, r0.getWidth())));

        auto r1 = rowOf();
        r1.removeFromLeft (50);
        euclidPulses.setBounds (r1.removeFromLeft (150));
        r1.removeFromLeft (50);
        euclidRotate.setBounds (r1.removeFromLeft (150));
        r1.removeFromLeft (8);
        euclidButton.setBounds (r1.removeFromLeft (64));
        r1.removeFromLeft (6);
        allOnButton.setBounds (r1.removeFromLeft (64));

        auto r2 = rowOf();
        const auto third = (r2.getWidth() - 3 * 60) / 3;

        for (auto* sld : { &arpPhrase, &arpVariation, &arpReturn })
        {
            r2.removeFromLeft (60);
            sld->setBounds (r2.removeFromLeft (third));
        }

        auto r3 = rowOf();
        r3.removeFromLeft (60);
        varyPitch.setBounds (r3.removeFromLeft (70));
        varyVelocity.setBounds (r3.removeFromLeft (84));
        varyRhythm.setBounds (r3.removeFromLeft (76));

        for (auto* sld : { &arpAccent, &arpHumanTime, &arpHumanVel })
        {
            r3.removeFromLeft (58);
            sld->setBounds (r3.removeFromLeft ((r3.getWidth() - 2 * 58) / (sld == &arpHumanVel ? 1 : (sld == &arpAccent ? 3 : 2))));
        }

        auto r4 = rowOf (10);
        ruleWhen.setBounds (r4.removeFromLeft (160));

        for (auto* sld : { &ruleN, &ruleOffset })
        {
            r4.removeFromLeft (40);
            sld->setBounds (r4.removeFromLeft (110));
        }

        r4.removeFromLeft (6);
        ruleAction.setBounds (r4.removeFromLeft (120));
        r4.removeFromLeft (54);
        ruleAmount.setBounds (r4.removeFromLeft (120));
        r4.removeFromLeft (6);
        addRule.setBounds (r4.removeFromLeft (50));

        auto r5 = rowOf();
        grammarPresets.setBounds (r5.removeFromLeft (160));
        r5.removeFromLeft (6);
        removeRule.setBounds (r5.removeFromLeft (96));
        r5.removeFromLeft (6);
        clearRules.setBounds (r5.removeFromLeft (90));

        gp.removeFromTop (6);
        rulesList.setBounds (gp);
    }

    // Sequencer panel: also uses the info area.
    {
        auto qp = panelArea.withBottom (bottom.getBottom());
        auto r0 = qp.removeFromTop (24);

        for (auto [c, w] : std::initializer_list<std::pair<juce::Component*, int>> {
                 { &seqTitle, 96 }, { &seqPatternBox, 104 }, { &seqName, 120 }, { &seqDuplicate, 80 }, { &seqClear, 56 },
                 { &seqModeBox, 150 }, { &seqRateBox, 70 } })
        {
            c->setBounds (r0.removeFromLeft (w));
            r0.removeFromLeft (6);
        }

        r0.removeFromLeft (44);
        seqSwing.setBounds (r0);

        qp.removeFromTop (6);
        auto r1 = qp.removeFromTop (22);

        for (auto& b : stepPageButtons)
            b.setBounds (r1.removeFromLeft (50).reduced (1, 0));

        r1.removeFromLeft (8);
        lanePageButton.setBounds (r1.removeFromLeft (76));
        r1.removeFromLeft (8);
        seqFill.setBounds (r1.removeFromLeft (56));
        seqUndo.setBounds (r1.removeFromLeft (52));
        r1.removeFromLeft (4);
        seqRedo.setBounds (r1.removeFromLeft (52));
        r1.removeFromLeft (8);
        clockIn.setBounds (r1.removeFromLeft (68));
        clockOut.setBounds (r1.removeFromLeft (76));
        linkPort.setBounds (r1.removeFromLeft (74));
        r1.removeFromLeft (8);
        seqInfo.setBounds (r1);

        auto editorRow = qp.removeFromBottom (24);
        auto laneRow = editorRow;
        qp.removeFromBottom (6);
        auto stepRow = qp.removeFromBottom (24);
        qp.removeFromBottom (6);
        qp.removeFromTop (6);
        seqGrid.setBounds (qp);

        const auto cellWidth = (stepRow.getWidth() - 6 * 52) / 6;

        for (auto* sld : { &stepVelocity, &stepGate, &stepChance, &stepRatchet, &stepMicro, &stepPitch })
        {
            stepRow.removeFromLeft (52);
            sld->setBounds (stepRow.removeFromLeft (cellWidth));
        }

        laneNote.setBounds (laneRow.removeFromLeft (150));
        laneRow.removeFromLeft (4);
        laneOut.setBounds (laneRow.removeFromLeft (170));
        laneRow.removeFromLeft (52);
        laneLength.setBounds (laneRow.removeFromLeft (150));
        laneRow.removeFromLeft (12);
        stepCondition.setBounds (laneRow.removeFromLeft (190));
    }

    // Evolve panel: also uses the info area.
    {
        auto ep = panelArea.withBottom (bottom.getBottom());
        auto rowOf = [&ep] (int gap = 6) { ep.removeFromTop (gap); return ep.removeFromTop (24); };
        auto place = [] (juce::Rectangle<int>& r, juce::Component& c, int w, int gap = 6) { c.setBounds (r.removeFromLeft (w)); r.removeFromLeft (gap); };

        auto r0 = ep.removeFromTop (24);
        place (r0, evolveTitle, 92);
        place (r0, evolveScope, 120);

        for (auto* b : { &xReverse, &xLeft, &xRight, &xDouble, &xHalve, &xExpand, &xContract })
            place (r0, *b, b == &xDouble || b == &xHalve ? 40 : 66, 4);

        r0.removeFromLeft (8);
        place (r0, evolveUndo, 52, 4);
        place (r0, evolveRedo, 52);

        auto r1 = rowOf();
        place (r1, velocityCurve, 120);
        r1.removeFromLeft (44);
        place (r1, curveDepth, 130);
        place (r1, applyCurve, 54, 24);
        r1.removeFromLeft (52);
        place (r1, offbeatChance, 150);
        place (r1, applyProfile, 54);

        auto r2 = rowOf (10);
        place (r2, mutateTitle, 92);

        for (auto& t : geneToggles)
            place (r2, t, 82, 2);

        for (auto sliders : { std::array<juce::Slider*, 4> { &mutIntensity, &mutPreserve, &mutDensity, nullptr },
                              std::array<juce::Slider*, 4> { &mutPitch, &mutVelocity, &mutTiming, &mutSeed } })
        {
            auto r = rowOf();
            const auto w = (r.getWidth() - 4 * 60) / 4;

            for (auto* sld : sliders)
            {
                r.removeFromLeft (60);
                auto slot = r.removeFromLeft (w);

                if (sld != nullptr)
                    sld->setBounds (slot);
            }
        }

        auto r5 = rowOf();
        r5.removeFromLeft (92);
        place (r5, mutateButton, 80);
        place (r5, compareButton, 70, 24);
        place (r5, donorPattern, 140);
        place (r5, combineButton, 96);

        auto r6 = rowOf (10);
        place (r6, weaveTitle, 92);
        place (r6, weaveAccent, 150);
        r6.removeFromLeft (50);
        place (r6, weaveAmount, 120, 12);
        place (r6, weaveFill, 130);
        r6.removeFromLeft (40);
        place (r6, weaveEvery, 110, 12);
        place (r6, weavePitch, 130);

        ep.removeFromTop (8);
        genomeInfo.setBounds (ep);
    }

    // Chop panel: chop tools on the left, the Repeat XY pad + gate/swing/latch on the right; also uses the info area.
    {
        auto cp = panelArea.withBottom (bottom.getBottom());
        auto right = cp.removeFromRight (juce::jmin (260, cp.getWidth() / 3));
        cp.removeFromRight (12);
        auto row = [&cp] (int h = 24) { auto r = cp.removeFromTop (h); cp.removeFromTop (8); return r; };
        auto r0 = row();
        chopTitle.setBounds (r0.removeFromLeft (56));
        chopMode.setBounds (r0.removeFromLeft (210));
        r0.removeFromLeft (6);
        chopGrid.setBounds (r0.withWidth (120));
        chopSensitivity.setBounds (r0.removeFromLeft (170));
        r0.removeFromLeft (6);
        chopButton.setBounds (r0.removeFromLeft (70));
        auto r1 = row();
        for (auto* c : { (juce::Component*) &chopSnap, (juce::Component*) &slicesToPads, (juce::Component*) &chopKitToPads })
        {
            c->setBounds (r1.removeFromLeft (118));
            r1.removeFromLeft (6);
        }
        levelsMode.setBounds (r1.removeFromLeft (170));
        auto r2 = row (58);
        for (auto [knob, label] : { std::pair { &jogLeft, &jogLeftLabel }, std::pair { &jogRight, &jogRightLabel } })
        {
            auto col = r2.removeFromLeft (56);
            label->setBounds (col.removeFromTop (12));
            knob->setBounds (col);
            r2.removeFromLeft (4);
        }
        r2.removeFromLeft (6);
        auto jogCol = r2.removeFromLeft (150);
        jogStep.setBounds (jogCol.removeFromTop (24));
        jogCol.removeFromTop (4);
        jogZero.setBounds (jogCol.removeFromTop (24));
        r2.removeFromLeft (6);
        auto infoCol = r2;
        jogMpk.setBounds (infoCol.removeFromTop (24).withWidth (170));
        jogInfo.setBounds (infoCol.withTrimmedTop (4));
        chopInfo.setBounds (row (20));

        repeatPad.setBounds (right.removeFromTop (juce::jmin (110, right.getHeight() - 60)));
        right.removeFromTop (6);
        auto rr = right.removeFromTop (22);
        repeatLatch.setBounds (rr.removeFromRight (64));
        repeatGate.setBounds (rr);
        right.removeFromTop (4);
        repeatSwing.setBounds (right.removeFromTop (22).withTrimmedRight (64));
    }

    // Chord panel: settings on the left, the chord now playing on the right, the pad chord chart below.
    {
        auto hp = panelArea.withBottom (bottom.getBottom());
        auto right = hp.removeFromRight (juce::jmin (220, hp.getWidth() / 4));
        hp.removeFromRight (12);
        auto row = [&hp] (int h = 24) { auto r = hp.removeFromTop (h); hp.removeFromTop (6); return r; };
        auto r0 = row();
        chordTitle.setBounds (r0.removeFromLeft (60));
        for (auto [c, w] : std::initializer_list<std::pair<juce::Component*, int>> { { &chordsMode, 210 }, { &chordShapeBox, 130 },
                                                                                     { &chordVoicingBox, 150 } })
        {
            c->setBounds (r0.removeFromLeft (w));
            r0.removeFromLeft (6);
        }
        auto r1 = row();
        r1.removeFromLeft (60);
        chordRenderBox.setBounds (r1.removeFromLeft (170));
        r1.removeFromLeft (6);
        chordStrum.setBounds (r1.removeFromLeft (230));
        auto r2 = row();
        r2.removeFromLeft (60);
        for (auto& b : chordVoiceBoxes)
        {
            b.setBounds (r2.removeFromLeft (124));
            r2.removeFromLeft (6);
        }
        chordPadNames.setBounds (row (40));
        auto r3 = row();
        nextLabel.setBounds (r3.removeFromLeft (54));
        r3.removeFromLeft (6);
        for (auto& b : nextChordButtons)
        {
            b.setBounds (r3.removeFromLeft (118));
            r3.removeFromLeft (4);
        }
        auto r4 = row();
        r4.removeFromLeft (60);
        for (auto [c, w] : std::initializer_list<std::pair<juce::Component*, int>> { { &moodBox, 160 }, { &progLengthBox, 96 },
                                                                                     { &progLibraryOnly, 120 }, { &generateButton, 80 }, { &progToSeqButton, 64 } })
        {
            c->setBounds (r4.removeFromLeft (w));
            r4.removeFromLeft (6);
        }
        progressionLabel.setBounds (row (20).withTrimmedLeft (60));

        chordNow.setBounds (right.removeFromTop (30));
        right.removeFromTop (6);
        chordSound.setBounds (right.removeFromTop (20));
        right.removeFromTop (6);
        chordUseSlice.setBounds (right.removeFromTop (24).withWidth (160));
        right.removeFromTop (6);
        chordMidiOutBox.setBounds (right.removeFromTop (24).withWidth (200));
    }

    // Kit panel: timbre map on the left, controls on the right; also uses the info area.
    {
        auto kp = panelArea.withBottom (bottom.getBottom());
        timbreMap.setBounds (kp.removeFromLeft (juce::jmin (kp.getHeight(), 300)));
        kp.removeFromLeft (12);
        auto row = [&kp] (int h = 24) { auto r = kp.removeFromTop (h); kp.removeFromTop (6); return r; };
        auto r0 = row();
        kitTitle.setBounds (r0.removeFromLeft (50));
        sliceClass.setBounds (r0.removeFromLeft (200));
        r0.removeFromLeft (6);
        laneClass.setBounds (r0.removeFromLeft (180));
        auto r1 = row();
        separateButton.setBounds (r1.removeFromLeft (112));
        r1.removeFromLeft (6);
        deconstructButton.setBounds (r1.removeFromLeft (120));
        r1.removeFromLeft (44);
        hitSensitivity.setBounds (r1.removeFromLeft (110));
        r1.removeFromLeft (6);
        retargetButton.setBounds (r1.removeFromLeft (124));
        auto r2 = row();
        for (auto* b : { &stepToSlice, &stepToTimbre, &stepToPad })
        {
            b->setBounds (r2.removeFromLeft (110));
            r2.removeFromLeft (6);
        }
        extractAiButton.setBounds (r2.removeFromLeft (130));
        auto rTeach = row();
        for (auto* b : { &teachKick, &teachSnare, &teachHat, &teachClear })
        {
            b->setBounds (rTeach.removeFromLeft (110));
            rTeach.removeFromLeft (6);
        }
        auto rStems = row();
        for (auto* b : { (juce::Component*) &kitToPads, (juce::Component*) &showStems, (juce::Component*) &drumOutputs })
        {
            b->setBounds (rStems.removeFromLeft (110));
            rStems.removeFromLeft (6);
        }
        splitStemsButton.setBounds (rStems.removeFromLeft (124));
        auto r3 = row();
        chordMode.setBounds (r3.removeFromLeft (190));
        r3.removeFromLeft (6);
        chordInput.setBounds (r3.removeFromLeft (190));
        r3.removeFromLeft (44);
        chordSplit.setBounds (r3.removeFromLeft (130));
        auto r4 = row (20);
        chordInfo.setBounds (r4.removeFromLeft (220));
        kitInfo.setBounds (r4);
        kp.removeFromTop (14);                        // knob labels sit above
        auto classKnobRow = kp.removeFromTop (64);
        const auto w = classKnobRow.getWidth() / neuro::numDrumClasses;
        for (auto& k : classLevels)
            k.setBounds (classKnobRow.removeFromLeft (w));
    }

    auto ap = panelArea;
    gesturePad.setBounds (ap.removeFromRight (juce::jmin (ap.getHeight(), 130)));
    ap.removeFromRight (10);
    auto arpRow0 = ap.removeFromTop (22);
    arpTitle.setBounds (arpRow0.removeFromLeft (130));
    arpOn.setBounds (arpRow0.removeFromLeft (60));
    arpLatch.setBounds (arpRow0.removeFromLeft (80));
    arpActivity.setBounds (arpRow0);
    ap.removeFromTop (6);
    auto arpRow1 = ap.removeFromTop (24);

    for (auto [box, w] : { std::pair { &arpDirection, 160 }, { &arpRate, 80 }, { &arpRetrigger, 160 } })
    {
        box->setBounds (arpRow1.removeFromLeft (w));
        arpRow1.removeFromLeft (6);
    }

    for (auto row : { std::array<juce::Slider*, 4> { &arpGate, &arpSwing, &arpChance, nullptr },
                      std::array<juce::Slider*, 4> { &arpOctaves, &arpRepeats, &arpVelocity, &arpSeed } })
    {
        ap.removeFromTop (8);
        auto r = ap.removeFromTop (24);
        const auto cellWidth = (r.getWidth() - 4 * 56) / 4;

        for (auto* sld : row)
        {
            r.removeFromLeft (56); // attached label
            auto slot = r.removeFromLeft (cellWidth);

            if (sld != nullptr)
                sld->setBounds (slot);
        }
    }

    auto sp = panelArea;
    auto& bottomPanel = sp; // slice panel rows below
    sliceTitle.setBounds (bottomPanel.removeFromTop (22));
    auto row = bottomPanel.removeFromTop (26);
    stretch.setBounds (row.removeFromLeft (juce::jmin (320, row.getWidth() - 220)));

    for (auto* b : { &halfButton, &doubleButton, &resetButton })
    {
        row.removeFromLeft (4);
        b->setBounds (row.removeFromLeft (44));
    }

    row.removeFromLeft (4);
    allButton.setBounds (row.removeFromLeft (84));

    bottomPanel.removeFromTop (4);
    auto row2 = bottomPanel.removeFromTop (24);
    targetSeconds.setBounds (row2.removeFromLeft (70));
    row2.removeFromLeft (8);
    preserveTransients.setBounds (row2.removeFromLeft (150));
    durationInfo.setBounds (row2);

    bottomPanel.removeFromTop (4);
    auto row3 = bottomPanel.removeFromTop (26);

    for (auto& b : noteButtons)
        b.setBounds (row3.removeFromLeft (30));

    row3.removeFromLeft (6);
    octaveDown.setBounds (row3.removeFromLeft (40));
    octaveUp.setBounds (row3.removeFromLeft (40));
    row3.removeFromLeft (6);
    semitoneInfo.setBounds (row3.removeFromLeft (48));
    fineCents.setBounds (row3.removeFromLeft (juce::jmax (100, row3.getWidth() - 120)));
    row3.removeFromLeft (6);
    pitchMode.setBounds (row3);

    bottomPanel.removeFromTop (4);
    auto row4 = bottomPanel.removeFromTop (24);
    rootNote.setBounds (row4.removeFromLeft (130));
    row4.removeFromLeft (8);
    pitchInfo.setBounds (row4);

    info.setBounds (bottom.reduced (0, 4));
}
