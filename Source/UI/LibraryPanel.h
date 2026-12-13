#pragma once

#include "../Library/KeyBank.h"
#include "../Library/SampleLibrary.h"
#include "../PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>

// The sample library browser (opens over the waveform). Search your own folders by type, pack, name, BPM and key;
// click to preview, double-click to load, build a 16-pad kit from one-shots (or let Auto kit pick one).
// Drop audio files or folders on it (any number): the Key Bank analyses each one and files it by key.
class LibraryPanel : public juce::Component,
                     public juce::FileDragAndDropTarget,
                     private juce::ListBoxModel,
                     private juce::Timer
{
public:
    explicit LibraryPanel (NeuroMPCProcessor& p) : proc (p)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &sectionBox, &addFolderButton, &addSectionButton, &rescanButton, &search, &typeBox,
                                                                 &packBox, &status, &list, &previewToggle, &loadButton, &addToKitButton, &stopButton,
                                                                 &kitTitle, &autoKitButton, &samePackToggle, &kitToPadsButton, &clearKitButton, &closeButton,
                                                                 &addFilesButton, &keyBox, &fitsToggle, &bankHint })
            addAndMakeVisible (c);

        for (auto& slot : slots)
            addAndMakeVisible (slot);

        search.setTextToShowWhenEmpty ("Search: name, pack, 140 bpm, Cmin...", juce::Colours::grey);
        search.onTextChange = [this] { refresh(); };
        search.onReturnKey = [this] { list.grabKeyboardFocus(); };

        typeBox.addItem ("All types", 1);
        typeBox.addItem ("One-shots", 2);
        typeBox.addItem ("Loops", 3);
        typeBox.addSeparator();
        for (int t = 0; t < neuro::numSampleTypes; ++t)
            typeBox.addItem (neuro::sampleTypeNames[t], 10 + t);
        typeBox.setSelectedId (1, juce::dontSendNotification);
        typeBox.onChange = [this] { refresh(); };

        keyBox.addItem ("All keys", 1);
        keyBox.addSectionHeading ("Keys");
        for (int pc = 0; pc < 12; ++pc)
            for (int minor = 0; minor < 2; ++minor)
                keyBox.addItem (juce::String (neuro::pitchClassName (pc)) + (minor ? " minor" : " major"), 100 + pc * 2 + minor);
        keyBox.addSectionHeading ("Single notes (808s, stabs, tuned one-shots)");
        for (int pc = 0; pc < 12; ++pc)
            keyBox.addItem (juce::String (neuro::pitchClassName (pc)) + " note", 200 + pc);
        keyBox.addSeparator();
        keyBox.addItem ("No key (drums, noise)", 300);
        keyBox.setSelectedId (1, juce::dontSendNotification);
        keyBox.setTooltip ("Show only samples in this key (works in every section; the Key Bank analyses the audio)");
        keyBox.onChange = [this] { refresh(); };
        fitsToggle.setTooltip ("With a key chosen: also its relative major/minor and the single notes in its scale - everything that fits");
        fitsToggle.onClick = [this] { refresh(); };
        addFilesButton.setTooltip ("Add audio files or folders to the Key Bank: each is analysed for its key and copied into ~/Music/NEURO MPC/Key Bank/<key>");
        addFilesButton.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Add samples to the Key Bank", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      juce::StringArray paths;
                                      for (const auto& f : fc.getResults())
                                          paths.add (f.getFullPathName());
                                      importToBank (paths);
                                  });
        };
        bankHint.setText ("Drop audio files or folders here (any number): each is analysed and filed by key in the Key Bank", juce::dontSendNotification);
        bankHint.setFont (juce::FontOptions (11.0f));
        bankHint.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.5f));
        packBox.onChange = [this] { refresh(); };
        sectionBox.onChange = [this] { packsShownFor = -1; refresh(); };

        addFolderButton.setTooltip ("Add a folder of samples to this section (indexed in place, nothing is copied)");
        addFolderButton.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Add a sample folder", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      if (fc.getResult().isDirectory())
                                          library->addFolder (currentSection(), fc.getResult());
                                  });
        };
        addSectionButton.setTooltip ("New section (e.g. Melodies, Vocals, FX), then add folders to it");
        addSectionButton.onClick = [this]
        {
            auto* w = new juce::AlertWindow ("New section", "Name the section, then add folders to it.", juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", "Melodies");
            w->addButton ("Create", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
            {
                if (r == 1)
                {
                    const auto index = library->addSection (w->getTextEditorContents ("name"));
                    rebuildSections();
                    sectionBox.setSelectedId (index + 1);
                }
            }), true);
        };
        rescanButton.setTooltip ("Index the folders again (after adding or removing samples)");
        rescanButton.onClick = [this] { library->rescan(); };

        list.setModel (this);
        list.setRowHeight (20);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff101218));
        list.setMultipleSelectionEnabled (false);

        previewToggle.setToggleState (true, juce::dontSendNotification);
        previewToggle.setTooltip ("Play each sample when you select it (arrow keys browse)");
        loadButton.setTooltip ("Load the selected sample to slice and play (double-click does the same)");
        loadButton.onClick = [this] { loadSelected(); };
        addToKitButton.setTooltip ("Put the selected sample on the highlighted kit pad, then move to the next pad");
        addToKitButton.onClick = [this] { addSelectedToKit(); };
        stopButton.onClick = [this] { proc.stopPreview(); };

        kitTitle.setText ("KIT  (click a pad to target it, right-click to clear)", juce::dontSendNotification);
        kitTitle.setFont (juce::FontOptions (11.0f));

        for (int i = 0; i < (int) slots.size(); ++i)
        {
            auto& slot = slots[(size_t) i];
            slot.setClickingTogglesState (false);
            slot.onClick = [this, i]
            {
                if (juce::ModifierKeys::currentModifiers.isPopupMenu()) { kit[(size_t) i] = {}; }
                else if (kit[(size_t) i].path.isNotEmpty() && targetSlot == i && previewToggle.getToggleState()) { proc.previewFile (kit[(size_t) i].path); }
                targetSlot = i;
                updateSlots();
            };
        }

        autoKitButton.setTooltip ("Pick a kit for you in MPC order: kick, snare, hats, clap, 808, percs, cymbal, tom, FX, vox");
        autoKitButton.onClick = [this] { autoKit(); };
        samePackToggle.setToggleState (true, juce::dontSendNotification);
        samePackToggle.setTooltip ("Auto kit takes every sound from one pack when it can (a kit that belongs together)");
        kitToPadsButton.setTooltip ("Build the kit: one WAV in ~/Music/NEURO MPC/Kits, a slice per sound, on pads A1-A16");
        kitToPadsButton.onClick = [this] { buildKit(); };
        clearKitButton.onClick = [this] { kit = {}; targetSlot = 0; updateSlots(); };
        closeButton.onClick = [this] { proc.stopPreview(); setVisible (false); if (onClose) onClose(); };

        status.setFont (juce::FontOptions (11.0f));
        status.setJustificationType (juce::Justification::centredRight);
        rebuildSections();
        updateSlots();
        startTimerHz (4);
    }

    ~LibraryPanel() override { list.setModel (nullptr); }

    std::function<void()> onClose, onLoaded;

    // ---- Key Bank drops ----
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (const auto& f : files)
            if (juce::File (f).isDirectory() || neuro::SampleLibrary::isAudioFile (juce::File (f)))
                return true;
        return false;
    }

    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override { dragOver = false; repaint(); importToBank (files); }

    void importToBank (const juce::StringArray& files)
    {
        if (files.isEmpty())
            return;

        bank->importFiles (files);
        selectBankWhenReady = true;
        updateStatus();
    }

    void visibilityChanged() override
    {
        if (isVisible())
        {
            library->rescanIfStale();
            refresh();
            search.grabKeyboardFocus();
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xf0181a22));
        g.setColour (juce::Colours::white.withAlpha (0.15f));
        g.drawRect (getLocalBounds());

        if (dragOver)
        {
            g.setColour (juce::Colour (0xffffe14a));
            g.drawRect (getLocalBounds(), 3);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        auto top = r.removeFromTop (24);
        closeButton.setBounds (top.removeFromRight (24));
        top.removeFromRight (6);
        sectionBox.setBounds (top.removeFromLeft (130));
        top.removeFromLeft (4);
        for (auto* b : { &addFolderButton, &addSectionButton, &rescanButton })
        {
            b->setBounds (top.removeFromLeft (b == &rescanButton ? 64 : 70));
            top.removeFromLeft (4);
        }
        top.removeFromLeft (6);
        typeBox.setBounds (top.removeFromLeft (130));
        top.removeFromLeft (4);
        packBox.setBounds (top.removeFromLeft (200));
        top.removeFromLeft (6);
        status.setBounds (top.removeFromRight (150));
        search.setBounds (top);

        r.removeFromTop (4);
        auto bankRow = r.removeFromTop (22);
        addFilesButton.setBounds (bankRow.removeFromLeft (70));
        bankRow.removeFromLeft (4);
        keyBox.setBounds (bankRow.removeFromLeft (130));
        bankRow.removeFromLeft (4);
        fitsToggle.setBounds (bankRow.removeFromLeft (80));
        bankRow.removeFromLeft (6);
        bankHint.setBounds (bankRow);

        r.removeFromTop (6);
        auto right = r.removeFromRight (juce::jmin (330, r.getWidth() / 3));
        r.removeFromRight (8);
        auto buttons = r.removeFromBottom (24);
        r.removeFromBottom (4);
        list.setBounds (r);
        previewToggle.setBounds (buttons.removeFromLeft (90));
        for (auto* b : { &loadButton, &addToKitButton, &stopButton })
        {
            b->setBounds (buttons.removeFromLeft (b == &stopButton ? 50 : 90));
            buttons.removeFromLeft (4);
        }

        kitTitle.setBounds (right.removeFromTop (16));
        auto kitButtons = right.removeFromBottom (24);
        right.removeFromBottom (4);
        const auto cell = juce::jmin (right.getWidth() / 4, right.getHeight() / 4);
        auto grid = right.withSizeKeepingCentre (cell * 4, cell * 4);
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 4; ++col) // MPC layout: pad 1 bottom left
                slots[(size_t) ((3 - row) * 4 + col)].setBounds (grid.getX() + col * cell, grid.getY() + row * cell, cell - 3, cell - 3);
        for (auto* b : std::initializer_list<juce::Component*> { &autoKitButton, &samePackToggle, &kitToPadsButton, &clearKitButton })
        {
            b->setBounds (kitButtons.removeFromLeft (b == &kitToPadsButton ? 90 : b == &samePackToggle ? 84 : 70));
            kitButtons.removeFromLeft (4);
        }
    }

    // ---- ListBoxModel ----
    int getNumRows() override { return (int) results.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (row < 0 || row >= (int) results.size())
            return;

        const auto& e = results[(size_t) row];
        if (selected) g.fillAll (juce::Colour (0xff3a3f10));
        else if (row % 2) g.fillAll (juce::Colours::white.withAlpha (0.03f));

        auto r = juce::Rectangle<int> (0, 0, width, height).reduced (6, 0);
        g.setFont (juce::FontOptions (12.0f));
        g.setColour (juce::Colour (0xffffe14a).withAlpha (0.85f));
        g.drawText (neuro::sampleTypeNames[(int) e.info.type], r.removeFromLeft (84), juce::Justification::centredLeft);
        const auto key = neuro::bankKeyOf (e.info);

        // Key Bank: a line where one key's group ends and the next begins.
        if (row > 0 && bankSectionShown && neuro::bankGroupOrder (neuro::bankKeyOf (results[(size_t) row - 1].info)) != neuro::bankGroupOrder (key))
        {
            g.setColour (juce::Colour (0xffffe14a).withAlpha (0.5f));
            g.fillRect (0, 0, width, 1);
        }

        auto meta = juce::String();
        if (e.info.bpm > 0) meta << e.info.bpm << " bpm  ";
        if (key.kind != neuro::BankKey::Kind::none) meta << juce::String (neuro::bankGroupName (key)) << (key.guess ? "?" : "");
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.drawText (meta, r.removeFromRight (130), juce::Justification::centredRight);
        g.drawText (e.pack, r.removeFromRight (juce::jmin (260, r.getWidth() / 3)), juce::Justification::centredLeft, true);
        g.setColour (juce::Colours::white);
        g.drawText (e.name, r, juce::Justification::centredLeft, true);
    }

    void selectedRowsChanged (int row) override
    {
        if (previewToggle.getToggleState() && row >= 0 && row < (int) results.size())
            proc.previewFile (results[(size_t) row].path);
    }

    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { loadSelected(); }
    void returnKeyPressed (int) override { addSelectedToKit(); }

    juce::String getTooltipForRow (int row) override { return row >= 0 && row < (int) results.size() ? results[(size_t) row].path : juce::String(); }

private:
    NeuroMPCProcessor& proc;
    juce::SharedResourcePointer<neuro::SampleLibrary> library;
    juce::SharedResourcePointer<neuro::KeyBank> bank;
    juce::ComboBox keyBox;
    juce::ToggleButton fitsToggle { "Fits key" };
    juce::TextButton addFilesButton { "+ Files" };
    juce::Label bankHint;
    bool dragOver = false, selectBankWhenReady = false, bankSectionShown = false;
    juce::ComboBox sectionBox, typeBox, packBox;
    juce::TextButton addFolderButton { "+ Folder" }, addSectionButton { "+ Section" }, rescanButton { "Rescan" };
    juce::TextEditor search;
    juce::Label status, kitTitle;
    juce::ListBox list;
    juce::ToggleButton previewToggle { "Preview" }, samePackToggle { "Same pack" };
    juce::TextButton loadButton { "Load" }, addToKitButton { "-> Kit pad" }, stopButton { "Stop" };
    juce::TextButton autoKitButton { "Auto kit" }, kitToPadsButton { "Kit -> pads" }, clearKitButton { "Clear" }, closeButton { "X" };
    std::array<juce::TextButton, 16> slots;
    std::array<neuro::LibraryEntry, 16> kit {};
    std::vector<neuro::LibraryEntry> results;
    std::unique_ptr<juce::FileChooser> chooser;
    int targetSlot = 0, shownVersion = -1, packsShownFor = -1;
    std::mt19937 rng { std::random_device {}() };

    int currentSection() const { return juce::jmax (0, sectionBox.getSelectedId() - 1); }

    int currentType() const
    {
        const auto id = typeBox.getSelectedId();
        return id == 2 ? neuro::libraryOneShots : id == 3 ? neuro::libraryLoops : id >= 10 ? id - 10 : neuro::libraryAllTypes;
    }

    void rebuildSections()
    {
        const auto keep = sectionBox.getSelectedId();
        sectionBox.clear (juce::dontSendNotification);
        const auto sections = library->getSections();
        for (size_t i = 0; i < sections.size(); ++i)
            sectionBox.addItem (sections[i].name, (int) i + 1);
        sectionBox.setSelectedId (keep > 0 && keep <= (int) sections.size() ? keep : 1, juce::dontSendNotification);
    }

    void refresh()
    {
        if (packsShownFor != currentSection() || shownVersion != library->getVersion())
        {
            const auto keep = packBox.getText();
            packBox.clear (juce::dontSendNotification);
            packBox.addItem ("All packs", 1);
            const auto packs = library->getPacks (currentSection());
            for (int i = 0; i < packs.size(); ++i)
                packBox.addItem (packs[i], i + 2);
            const auto index = packs.indexOf (keep);
            packBox.setSelectedId (index >= 0 ? index + 2 : 1, juce::dontSendNotification);
            packsShownFor = currentSection();
        }

        const auto pack = packBox.getSelectedId() > 1 ? packBox.getText() : juce::String();
        const auto sections = library->getSections();
        bankSectionShown = currentSection() < (int) sections.size() && sections[(size_t) currentSection()].name == neuro::KeyBank::sectionName;
        results = library->query (currentSection(), currentType(), search.getText(), pack, 1000000, currentKeyFilter());
        list.updateContent();
        list.repaint();
        updateStatus();
    }

    neuro::LibraryKeyFilter currentKeyFilter() const
    {
        neuro::LibraryKeyFilter f;
        const auto id = keyBox.getSelectedId();
        f.any = id <= 1;
        if (id >= 100 && id < 124) f.key = { neuro::BankKey::Kind::key, (id - 100) / 2, (id - 100) % 2 == 1 };
        else if (id >= 200 && id < 212) f.key = { neuro::BankKey::Kind::note, id - 200 };
        f.fits = fitsToggle.getToggleState();
        return f;
    }

    void updateStatus()
    {
        if (bank->isImporting())
        {
            status.setText ("Analysing " + juce::String (bank->getDone()) + " / " + juce::String (bank->getTotal()), juce::dontSendNotification);
            return;
        }

        const auto sections = library->getSections();
        const auto noFolders = currentSection() < (int) sections.size() && sections[(size_t) currentSection()].roots.isEmpty();
        status.setText (library->isScanning() ? "Indexing... " + juce::String (library->getScanCount())
                        : noFolders ? juce::String ("Add a folder ->") : juce::String ((int) results.size()) + " samples",
                        juce::dontSendNotification);
    }

    void timerCallback() override
    {
        if (! isVisible())
            return;

        if (shownVersion != library->getVersion())
        {
            rebuildSections();

            // After a drop: show the Key Bank once its section exists and the rescan of it has finished.
            if (selectBankWhenReady && ! bank->isImporting() && ! library->isScanning())
            {
                const auto sections = library->getSections();
                for (size_t i = 0; i < sections.size(); ++i)
                    if (sections[i].name == neuro::KeyBank::sectionName)
                    {
                        sectionBox.setSelectedId ((int) i + 1, juce::dontSendNotification);
                        packsShownFor = -1;
                        selectBankWhenReady = false;
                    }
            }

            refresh();
            shownVersion = library->getVersion();
        }

        updateStatus();
    }

    const neuro::LibraryEntry* selected() const
    {
        const auto row = list.getSelectedRow();
        return row >= 0 && row < (int) results.size() ? &results[(size_t) row] : nullptr;
    }

    void loadSelected()
    {
        if (const auto* e = selected())
        {
            proc.stopPreview();
            juce::String error;
            if (proc.loadSample (juce::File (e->path), error) && onLoaded)
                onLoaded();
        }
    }

    void addSelectedToKit()
    {
        if (const auto* e = selected())
        {
            kit[(size_t) targetSlot] = *e;
            targetSlot = (targetSlot + 1) % (int) kit.size();
            updateSlots();
        }
    }

    void autoKit()
    {
        using T = neuro::SampleType;
        static constexpr T order[] { T::kick, T::snare, T::closedHat, T::openHat, T::clap, T::bass808, T::perc, T::rim,
                                     T::kick, T::snare, T::closedHat, T::cymbal, T::perc, T::tom, T::fx, T::vox };
        juce::String pack;

        if (samePackToggle.getToggleState())
            if (const auto kick = library->pickRandom (currentSection(), T::kick, packBox.getSelectedId() > 1 ? packBox.getText() : juce::String(), rng))
                pack = kick->pack;

        for (size_t i = 0; i < kit.size(); ++i)
        {
            auto pick = library->pickRandom (currentSection(), order[i], pack, rng);
            // Avoid the same sound twice (the second kick/snare/hat is a different one when the pack has it).
            for (int tries = 0; pick && tries < 4 && std::any_of (kit.begin(), kit.begin() + (long) i, [&] (const auto& k) { return k.path == pick->path; }); ++tries)
                pick = library->pickRandom (currentSection(), order[i], pack, rng);
            kit[i] = pick.value_or (neuro::LibraryEntry {});
        }

        targetSlot = 0;
        updateSlots();
    }

    void buildKit()
    {
        std::vector<juce::File> files;
        int last = -1;
        for (int i = 0; i < (int) kit.size(); ++i)
            if (kit[(size_t) i].path.isNotEmpty())
                last = i;

        if (last < 0)
            return;

        juce::String name;
        for (int i = 0; i <= last; ++i)
        {
            files.push_back (kit[(size_t) i].path.isNotEmpty() ? juce::File (kit[(size_t) i].path) : juce::File());
            if (name.isEmpty() && kit[(size_t) i].pack.isNotEmpty())
                name = kit[(size_t) i].pack.substring (0, 40);
        }

        proc.stopPreview();
        juce::String error;
        if (proc.buildKit (files, name + " kit", error))
        {
            if (onLoaded) onLoaded();
            closeButton.triggerClick();
        }
        else
        {
            status.setText (error, juce::dontSendNotification);
        }
    }

    void updateSlots()
    {
        for (int i = 0; i < (int) slots.size(); ++i)
        {
            auto& slot = slots[(size_t) i];
            const auto& e = kit[(size_t) i];
            slot.setButtonText ("A" + juce::String (i + 1) + "\n" + (e.path.isEmpty() ? juce::String ("-") : e.name.substring (0, 14)));
            slot.setTooltip (e.path.isEmpty() ? "Empty: select a sample and press -> Kit pad (or Return)" : e.path);
            slot.setColour (juce::TextButton::buttonColourId, i == targetSlot ? juce::Colour (0xff6a5c10)
                                                              : e.path.isEmpty() ? juce::Colour (0xff22252e) : juce::Colour (0xff343a48));
        }
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LibraryPanel)
};
