# Changelog

## 1.15.3 (2026-12-29): Opens in sandboxed hosts
- **Changed: the Audio Unit is now marked sandbox-safe.** Without it, a sandboxed host (Logic Pro 13) has to get permission to lower its security before the plug-in loads, and the editor may never appear.
- A sandboxed host cannot reopen samples stored in Downloads or Desktop. NEURO now says so and asks for the file to be moved to Music.
- **Fixed: samples listed twice** when a library section holds a folder and folders inside it.
- Fixed: adding or removing a section during a scan threw the scan away. It now scans again.
- Fixed: the Key Bank skipped a different sound that had the same name and size as one it already had, and could leave files waiting if they were dropped just as an import finished.
- Fixed: with all 32 voices in use, the oldest voice stopped dead, which could click. It now fades out over 5 ms.
- `cmake -DNEURO_INSTALL=OFF` builds without replacing the installed plug-ins, so a DAW can stay open.

## 1.15.2 (2026-12-27): Logic Pro 13
- **Fixed: the sample library, Key Bank index, presets and AI models were missing in Logic Pro 13.** Logic 13 is sandboxed, so "home" is a private folder there and the plug-in looked for its files in the wrong place. It now always uses your real home folder, so every DAW shows the same library.

## 1.15.1 (2026-12-14): Loops follow the DAW tempo
- **Fixed: loops didn't follow the DAW tempo** unless the file name or metadata said their BPM. Tempo Lock now **measures a loop's tempo from the audio** on load. It snaps to the tempo at which the file is exactly 1, 2, 4 ... 64 bars, so the loop doesn't drift against the song. One-shots, pads and tones still play at their own speed.
- **The octave nearest the song is used:** a 70 BPM loop in a 140 BPM song plays at its own speed instead of being slowed to half. A measured tempo that is double or half the real one stays in sync.
- **Sample BPM box** (next to Tempo lock): shows the sample's own tempo and where it came from (file tag, file name, measured, or typed). **Double-click to type the right tempo**; type 0 to stop following. A typed tempo is saved with the project.
- Measured on 154 of your loops that have a BPM in the name, with the name hidden: 105 (68%) are in sync with the song automatically, 34 (22%) play at their own speed until you type their BPM, and 15 (10%) get a wrong tempo. A BPM in the file name is still used first and is always right.

## 1.15.0 (2026-12-13): Key Bank
- **Key Bank:** drop any number of audio files or folders (1,000+) on the Library panel, or several files on the plugin. Each one is analysed for its key and copied into `~/Music/NEURO MPC/Key Bank/<key>/` (`C minor`, `G note`, `No key` ...). The originals stay where they are.
  - The key comes from the name first (`Bmin`), then one clear note (808s, stabs), then the audio key. Drums get no key. 808s are filed by note: 94% right on named 808s with the name hidden.
  - The work runs in parallel in the background: 1,000 real samples take about 13 s. Dropping the same file again adds nothing.
  - The Key Bank is a library section, grouped by key, so preview, load and kit building all work on it.
- **Key filter** in the library, for every section: any key, any note, or No key. **Fits key** also shows the relative major/minor and the notes in the scale.
- **+ Files** button in the library panel.
- Tests updated for the C-2 base note from v1.14.
- See Documentation/KEY_BANK.md.

## 1.14.0 (2026-12-02): Tempo Lock, C-2 base note, gapless kits
- **Tempo Lock** (toggle in the selectors row, **on by default**):
  - **On:** sample length follows the song tempo, and the **Transpose** knob re-pitches the sample *without* changing its speed — it stays locked to the song's tempo. Tempo-follow only engages when the sample's native BPM is actually known (from file metadata or the file name), so one-shots and tones are never warped.
  - **Off:** the sample plays at its original speed, and Transpose changes speed along with pitch (varispeed), the classic sampler behaviour.
- **Samples start at C-2 (MIDI note 0):** pad A1 / slice 1 now sits on the lowest key on the keyboard. The hardware pad layout (MPK notes 36–51 → pads 1–16) is unchanged — the controller mapping is decoupled from the internal pad base.
- **Drum kits pack from pad 1:** building a kit onto the pads now fills A1 upward with no gaps (previously the first slices could land on pads 5–8, leaving 1–4 empty).

## 1.13.0 (2026-11-19): Melodic engine
- **Four new arp modes** (ARP tab ▸ direction). They follow the song key and work from a single key:
  - **Scale run:** climbs the song scale from the lowest held note over the arp's octaves.
  - **Harmonic series:** plays the note's natural overtones (octave, 12th, 2 octaves, 17th, …), with the out-of-key 7th/11th harmonics bent into the scale. Octaves set how many.
  - **Tonnetz walk:** wanders by thirds, fourths and fifths, the Tonnetz's neighbours, always in key. It's seeded, so a walk repeats exactly and a new seed gives a new walk.
  - **Chord tones:** every held key becomes its in-key chord (hold D in C major → D F A), arpeggiated up. One finger plays a whole progression's arpeggios.
- These combine with everything the arp already had: rhythm patterns and Euclid, Grammar rules, Phrase Memory, swing, humanise.


## 1.12.0 (2026-11-19): Theory brain
- **Next** (CHORD tab): the four chords most likely to follow the last chord you played, each with its probability (e.g. after V: I). Click one to hear it on the chord pads.
  - The table is learned from real progressions: 110 from free-midi-chords (MIT), plus your own MASTER CHORD LIBRARY (7,600+ progressions, read from `~/Music/MP-Key/ChordLibrary.tsv` on your Mac, never shipped).
  - A functional-harmony prior fills in transitions the data never shows.
- **Progressions:**
  - pick a mood (Dark, Sad, Nostalgic, Triumphant… 18 moods) or **smart**, plus 4 or 8 chords, then press **Generate**;
  - **-> SEQ** writes the progression into the selected sequencer pattern on chord pads, one chord per bar (8 chords: two per bar);
  - **My library only** picks from your own library.
- **Chord MIDI out:** the chords you play also go out as MIDI notes on a chosen channel (plugin MIDI out and the Neuro Sampler Suite port), so GW-1 or any synth plays along. Note-offs follow the pads.
- **Parameters:** 1 new (`chordMidiOut`).


## 1.11.0 (2026-11-19): Jog chop, keys from file names
- **Jog chop** (CHOP tab):
  - **START** and **END** knobs move the selected slice's start and end very finely. The step is 1 sample, 0.1 ms, 1 ms, 10 ms, or follows the zoom.
  - The waveform zooms in around the marker while you turn, and the slice plays once the knob rests. **Zero-cross** lands every cut on a zero crossing, so it never clicks.
  - On the first slice, START cuts the head off; on the last, END cuts the tail off.
  - The knobs only count movement, so ordinary controller knobs work as jog wheels. **Knobs on MPK K5/K6** puts them on the MPK mini mk2 in one click; any knob can also be MIDI-learned.
- **Song key from the file name:** when a sample's name states its key (`120bpm Bmin`, `F#maj`, `G Minor`, `f sharp major`), that key is used on load. On 11 labelled loops the song key is now 11/11 right; audio analysis alone gets 6/11.
- **Key... menu:** "Use key from file name", plus the detector's two runners-up ("or: …"), so a wrong guess (usually a fifth away) is one click from right.
- **Key detection research** (Documentation/PITCH_ANALYSIS.md):
  - **Benchmark:** 713 labelled loops and the 11 test loops.
  - **What was tried:** a new peak-based, tuning-corrected profile and a trained model scored up to 5 points higher in cross-validation, but worse on the full test loops, so the detector is unchanged.
  - **Why it can't be perfect:** most misses are single stems whose few notes fit two neighbouring keys equally well.


## 1.10.0 (2026-11-19): Sample library
- **Library** (top bar): a browser for your own sample folders, organised in sections (Drums, Melodies, …). Folders are indexed in place; nothing is copied.
- **Every sample gets a type** from its name and folders: Kick, Snare, Clap, Rim, Closed/Open Hat, Cymbal, 808, Tom, Perc, FX, Vox, Instrument, Drum Loop, Break, Hat Loop, Perc Loop, Melodic Loop. BPM and key are also read from names. On a 51,407-file drum library: indexed in 2.7 s, 91% typed.
- **Search** across the library, filter by type and pack, click to preview, double-click to load.
- **Kit builder:**
  - put one-shots on 16 kit pads;
  - **Auto kit** picks a full kit in MPC order, from one pack (**Same pack**) when it can;
  - **Kit -> pads** turns it into one kit WAV with a slice per pad, with the pads named after the sounds.


## 1.9.0 (2026-11-19): Chords
- **New CHORD tab.** Chords are built from the song key, so they're always in key.
- **Harmonize:** every pitched slice plays the key's chord on its own note (A in C major plays A minor). This works from pads, Keys mode, the arp and the sequencer. Drums stay single.
- **Chord pads:** pads 1–8 of each bank are the key's chords I–VII plus the octave. Pads 9–16 are the same chords one shape richer (triads become 7ths, 7ths become 9ths). They play the chord sound (the Keys-mode slice; **Sound: selected slice** picks it), and empty pads play chords too.
- **7 shapes:** triad, 7th, 9th, sus2, sus4, power, 7sus4.
- **3 voicings:**
  - **Close:** each tone as near the slice's own pitch as possible, so it sounds cleanest.
  - **Drop 2:** an open, piano/guitar-style voicing.
  - **Wide:** the root an octave down.
- **Strum:** 0–120 ms between tones, low to high.
- **Timbre chords:** play each chord tone with a different slice, for example root = bass stem, 3rd = vocal chop, 5th = pad.
- **Keep length (default):** chord tones are rendered in the background, so the chord keeps the slice's timing. **Resample** is instant and classic.
- The CHORD tab shows the chord now playing (name + Roman numeral) and the 16 pad chords for the current key.
- 9 new automatable parameters, all MIDI-mappable.


## 1.8.0 (2026-11-12): Song key, chord names, Play In
- **Song key, set for you:** loading a sample detects its key and sets the **song key** (the root and scale boxes under the knobs). Keys mode, the arp and Chord-Lock follow it. Projects and presets keep their saved key; **Key... > Lock** keeps your own.
- **Better key detection:** the "bgate" key profiles (Faraldo et al.) and overtone subtraction. On labelled real melodies: 5 of 7 right, up from 3.
- **Stem-aware:** after **Split stems**, the key is read from the music without drums and used for the song and its stems.
- **Every slice is named:** pitch, chord (C, Am7, G7, C/E, F#m7b5 … 16 chord types with inversions) and key, shown in the SLICE tab.
- **Play In:** pick a key and every musical slice moves there by the smallest shift (−6 … +5 semitones), keeping its length (or Resample for the classic sound). Drums stay put unless you choose **All slices**. Set it once and every sample you load lands in that key.
- **Modes:** Dorian, Phrygian, Lydian, Mixolydian and Locrian added to the scales.

## 1.7.0 (2026-11-11): 128 slices, stem layer 2
- **Up to 128 slices, all playable:** 8 pad banks (**A–H**, 128 pads); Grid and Chop offer **128 slices**. Pads A1 upwards keep notes 36–127, the last 36 pads use notes 0–35, so every slice has its own MIDI note. REPEAT, Lock and the rate moved under the pads.
- **Stem layer 2:** Split stems also writes **Lows** and **Mids** (the music without drums and vocals, split at 200 Hz, zero-phase), so you get Vocals / Mids / Lows / Drums as well as Drums / Bass / Vocals / Other.
- **Note:** the Pad Bank parameter now has 8 choices; existing host automation of the bank parameter may need redrawing.

## 1.6.0 (2026-11-11): Stem splitting
- **Split stems (AI)** (KIT tab): splits a song into **Drums, Bass, Vocals and Other** WAVs (Demucs 4-source model, in-process, 84 MB download, SHA-256 pinned). Saved in `~/Music/NEURO MPC/Separated/<name> (stems)/`, ready to drag into Logic or Live.
- **Stems...** (was Show stems): load any stem to slice, chop or play on pads; go back to the original song; or show the folder in Finder.
- Tested: drums SDR -14.8 → 20.4 dB and bass SDR 8.0 → 34.5 dB on a drums + bass + chords test song.

## 1.5.0 (2026-11-11): Machine bodies
- **Each skin is now a full instrument body:** a bevelled chassis, a recessed screen bezel, a sunken pad well, raised faceplates behind the controls, and a speaker grille with an **NSS-1** badge under the pads.
  - **NEON 2K5:** charcoal plates on hex screws, yellow light leaking from the seams, an underlit pad well, glowing vents.
  - **3842:** chamfered glass slabs floating on magenta seams, calibration ticks around the screen, a perforated grille.
  - **GOLD:** engraved gold plates, domed screws, a black glass screen and pad well.
- Controls stay where they were. The body is drawn once per size or skin change, so the animated edge lights cost no more than before.

## 1.4.0 (2026-11-10): Now called Neuro Sampler Suite
- **New name:** NEURO MPC is now **Neuro Sampler Suite** (plugin, app, virtual MIDI port and title). The manufacturer shows as **Neuro**.
- **Nothing breaks:** same plugin codes, so existing Logic, Live and MPC projects load it. Presets, stems and the AI model stay in their existing `NEURO MPC` folders.
- **Upgrading:** delete the old `NEURO MPC` plugin files and app (see README). In GW-1, KAOSS NEXUS or other apps, pick **Neuro Sampler Suite** as the MIDI input.

## 1.3.0 (2026-11-06): Skins
- **Three looks that follow what you're doing** (Skin box: auto, or pick one):
  - **NEON 2K5** (sampling: SLICE, CHOP, KIT): neon yellow underlit controls, chasing disco-purple edge lights.
  - **3842** (sequencing: SEQ, ARP, GEN, EVOLVE): magenta and ice-white hairlines, machined lattice, corner brackets.
  - **GOLD** (PAD): brushed gold body, metal knobs, a glint travelling around the frame.
- Underlit pads and buttons, glowing knob arcs, a flash on every skin change. The choice is saved with the project.

## 1.2.0 (2026-11-01): CHOP screen and Note Repeat
- **Note Repeat:** **REPEAT** (hold) and **Lock** next to the bank buttons.
  - **Rates:** 1 bar … **1/128** with triplets.
  - **Gate:** 1–100 %, cuts even One-Shot samples (glitch).
  - **Also:** swing and latch. All MIDI mappable.
- **CHOP tab:**
  - **Chop modes:** transients, grid, kit (drums → pads) or manual.
  - **Snap to hits:** magnetic chop.
  - **Pads:** Slices → pads, Kit → pads, **16 Levels** (velocity / tune).
  - **Repeat XY pad:** hold to repeat; X = rate, Y = gate.
- **Waveform:** a crosshair with time, slices tinted by drum, and keys: Delete removes a marker, arrows nudge it or select slices, Space plays.
- Details in `Documentation/CHOP.md`.

## 1.1.2 (2026-10-31): Release of the 1.1.1 fixes
- Same features as 1.1.1. CI now builds on macOS 15 runners (GitHub retires macOS 14 images on 2026-11-02; the 1.1.1 build was cancelled by a runner brownout, so it was never released).

## 1.1.1 (2026-10-31): Fixes from the first real session
- **Fixed: silent pads in Logic.** With every output bus enabled (Logic's multi-output instrument), analysed slices played only on per-drum aux outputs, so the main channel was silent.
  - **Now:** everything plays on the main output. **KIT ▸ Drum outputs** turns separate per-drum outputs on.
  - **Regression test:** all buses enabled, main 0.79, kick bus 0.
- **Kit → pads:** Deconstruct and Separate drums now put the recognised drums on the pads in MPC order: A1 Kick, A2 Snare, A3 Closed Hat, A4 Open Hat, A5–A7 Toms, A8 Crash, A9 Ride, A10 Perc, A11 Tonal (the loudest hit of each). The other hits go on banks B–D, named and coloured. A **Kit → pads** button re-applies it.
- **Stems for Logic / Live:** Separate drums also writes one WAV per stem to `~/Music/NEURO MPC/Separated/<loop>/` (`<loop> - Kick.wav`, `Snare`, `Cymbals`, `Residual`), all with the same length and start, so they line up when dragged into a DAW. **KIT ▸ Show stems** opens the folder in Finder.
- **Pads after re-slicing:** if Auto-Slice, Grid, Clear or a new sample leaves every assigned pad pointing at a removed slice, the pads follow the new slices again instead of going silent. Saved projects are restored as saved.

## 1.1.0 (2026-10-31): Runs in unison with GW-1 and KAOSS NEXUS
- **Lane output:** SEQ ▸ **Out: sampler / MIDI ch N / sampler + MIDI ch N** per lane. MIDI lanes send note on/off on the step's exact sample to the plugin's MIDI output (Live: route to GW-1).
- **Link port:** SEQ ▸ **Link port** opens the virtual MIDI source **NEURO MPC**, which carries MIDI lanes and clock to GW-1, KAOSS NEXUS or any app (Logic, standalone). The audio thread hands messages to a 1 ms sender thread through a lock-free FIFO.
- **Partners:** GW-1 v2.5 and KAOSS NEXUS v1.2 follow MIDI clock (shared `MidiClock.h`) when no host transport plays.
- **Docs:** setup click by click in `Documentation/GMNI_LINK.md`.

## 1.0.0 (2026-10-31): Public MVP
- **Extract drums (AI):** Demucs (htdemucs fine-tuned drums, MIT) runs in-process via demucs.cpp, with no Python needed. It pulls the drum stem out of a full song, then runs Separate drums on it.
  - **Setup:** the model (84 MB) downloads on first use and is SHA-256 verified.
  - **Behaviour:** the extraction is multi-threaded, shows progress and can be cancelled.
  - **Test** (real drums + bass + chords): drums SDR goes from -14.8 dB (the mix) to **20.3 dB** (the stem).
- **Run in unison with an MPC:** MIDI clock **in** (Start / Continue / Stop / Song Position / tempo, sample-accurate, slewing so steps never repeat) and **out** (24 PPQN + Start/Stop). It works inside MPC 3 software through host sync and next to MPC hardware through the Standalone app.
  - **Tests:** 0 samples of error at 100 BPM, and under 1.5 ms with ±1 ms of jitter.
  - **Controls:** SEQ ▸ Clock in / Clock out.
- **Release:** tagged builds publish an ad-hoc signed zip with licences.
  - **Docs:** install steps in the README, an MPC guide and checklist in `MPC.md`, and the pre-release red team in `RELEASE_REDTEAM.md` (P2s fixed).
- **Limits and fixes:** Separate drums analyses at most the first 60 s, and the AI result is discarded if the sample changed during extraction.

## 0.5.0 (2026-10-31): Teach the kit
- **KIT ▸ Teach kick / snare / hat/cym, Clear taught** (all MIDI mappable): example hits from the loop become Separate drums' drum sounds. The learning step explains away overlapping drums and room sound, and each drum is limited to its own frequency range. The examples are tied to the loaded file.
- **Unusual synthetic kit:** kick F1 0.80 → 0.89. **Real loops with blindly picked examples:** Duncan snare 31% → 100%, Kyle kick 47% → 42%, the rest unchanged (details in `KIT.md`).

## 0.4.0 (2026-10-30): Separate drums (NMF)
- **Separate drums:** semi-adaptive NMF (after Wu & Lerch 2015) splits mixed drum loops into Kick / Snare / Cymbals / Residual stems that sum back to the original. It detects every drum's hits, including simultaneous ones, with sample-accurate timing and kick↔snare crosstalk rejection. A pattern plays the isolated drums on their own outputs.
- **Synthetic mixed loop:** kick and snare 100% / 100%, hats 100% / 88% (precision / recall). Real-loop results and limitations are in `KIT.md`.

## 0.3.1 (2026-10-30): field-tested
- **Loop Deconstructor:** estimates the loop's tempo (file tempo tag, else audio autocorrelation with whole-bar disambiguation; 6/6 on real Apple Drummer loops) and uses its true 1/16 grid (up to 4 bars) instead of squeezing the loop.
- **Hits classified in context** (band rises at each onset, stored as class overrides). Better than isolated analysis on full-kit recordings; still imperfect (see `KIT.md`).
- **Timbre map:** the noisiness axis is log-scaled, so real recordings spread out.
- **Tests:** the field-test tool verifies per-class outputs through the installed VST3 and AU binaries via JUCE plugin hosting.

## 0.3.0 (2026-10-30): kit intelligence
- **Sound fingerprints and drum classes** per slice (11 classes), with a timbre map and per-slice class override.
- **Timbre-Addressed Sequencing:** steps target a slice or a timbre point resolved on the current kit; Retarget to timbre; a timbre gene for Mutation.
- **Loop Deconstructor:** loop → pattern with one lane per kit piece, keeping velocity and groove.
- **12 stereo outputs** (Main plus one per class), with automatable per-class levels.
- **Chord-Lock:** tonal slices retune to the held chord (Resample or Keep length with pre-rendered variants).
- **KIT tab;** 14 new parameters (63 total); 205 MIDI-mappable controls.

## 0.2.0 (2026-10-29): MIDI mapping
- **MIDI Learn for every control:** 182 buttons, sliders and selectors, enforced by a test. Mapped messages are consumed. Parameter mappings run on the audio thread (and work with the editor closed); other controls run on the message thread.
- **Hardware pad banks:** "pads follow bank" plays NEURO pad *n* of the selected bank A–D, positionally. The bank selector is a mappable parameter (`padBank`), there is a learned hardware pad layout, and a pad MIDI channel filter (`padBankFollow`, `padChannel`).
- **Akai MPK mini mk2 template**, measured from a connected unit (knobs CC 1–8, pads 32–39 / 44–51 on ch 1).
- **Fixed:** closing the editor could crash the host (parameter attachments outlived their controls).
- **Fixed:** editing the arpeggiator pattern reset the learned hardware pad layout and wrote audio-thread state from the message thread. A Phase 12 edit had duplicated constructor code into `editArpProgram`.
- **Fixed:** the processor no longer stores ~0.5 MB of sequencer patterns inline.
- **Fixed:** MIDI acting on controls in hidden tabs now uses current values.

## 0.1.0 (2026-10-29): first complete build of the specification (Phases 1–15)
- **Sampler:** WAV/AIFF/FLAC/OGG/MP3 import; waveform with zoom; manual, transient and grid slicing with stable ids; 32-voice engine with one-shot/gate, envelopes, velocity and reverse support.
- **Per-slice time-stretch:** ×0.25–×4 with pitch preserved (Signalsmith Stretch), transient preservation, background rendering, deterministic renders.
- **Analysis:** YIN pitch with a polyphony check; chroma/Krumhansl–Kessler key with honest uncertainty; manual root correction.
- **Chromatic pitch:** ±24 st per slice with a 12-note selector, Resample or Keep-length modes; transpose, fine tune, bend and a pitch LFO with host sync; Keys mode with scale snapping.
- **Pads:** 64 pads in 4 banks, slice-by-id assignment, MIDI learn, layering, choke groups, level/tune/velocity, names and colours.
- **Arpeggiator:**
  - core: 10 directions, triplet rates, swing, probability, latch, retrigger, seeded randomness;
  - generative layer: rhythm pattern with accents and ratchets, Euclid, Arpeggio Grammar rules, Phrase Memory, humanise and a gesture pad.
- **Step sequencer:**
  - core: 16 patterns × 16 lanes, polymeter, per-step velocity/gate/probability/ratchet/microtiming/pitch, host-transport or free-running;
  - advanced: trig conditions, transformations with undo/redo, Pattern Genome, Mutation with A/B compare, and Phrase Weaving.
- **State:** 46 frozen automation parameters, versioned state with migration, fuzz-safe loading, missing-sample relink, presets.
- **Project:** CI workflow, contribution guide, architecture/build/testing docs, acceptance matrix with recorded results.
