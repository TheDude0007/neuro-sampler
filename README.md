# Neuro Sampler Suite

An open-source, MPC-style slice sampler for macOS: VST3 (Ableton Live), AU (Logic Pro), and Standalone. Interactive tour: [neuro-sampler-suite.vercel.app](https://neuro-sampler-suite.vercel.app) · 3D manual: [neuro-sampler-suite.vercel.app/manual](https://neuro-sampler-suite.vercel.app/manual). Developed independently by Collin Garchar.
C++20 · JUCE 9.0.4 (pinned) · CMake · AGPL-3.0.

> **Beta:** testers wanted. Start with the [15-minute test guide](Documentation/BETA.md), then [send feedback](https://github.com/TheDude0007/neuro-sampler/issues/new?template=beta_feedback.yml).

## Install (macOS, Apple Silicon)
1. Download `Neuro-Sampler-Suite-<version>-macOS-arm64.zip` from [Releases](../../releases) and unzip it.
2. Copy `Neuro Sampler Suite.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and `Neuro Sampler Suite.component` to `~/Library/Audio/Plug-Ins/Components/`. The Standalone `Neuro Sampler Suite.app` can go anywhere.
3. The builds are not notarized yet, so macOS blocks them on first use. Run this once in Terminal:
   `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Neuro Sampler Suite.vst3" ~/Library/Audio/Plug-Ins/Components/"Neuro Sampler Suite.component" /path/to/"Neuro Sampler Suite.app"`
4. **Upgrading from NEURO MPC (v1.3.0 or earlier)?** Delete the old `NEURO MPC.vst3`, `NEURO MPC.component` and `NEURO MPC.app` first. It's the same plugin under its new name, so your projects and presets still open.
5. Rescan plugins in your host: Logic, Live or MPC 3. To run alongside an MPC, see [Documentation/MPC.md](Documentation/MPC.md).

## Status: v1.15.1, public MVP + GW-1 / KAOSS NEXUS link

The acceptance status of each requirement, with evidence, is in [Documentation/ACCEPTANCE.md](Documentation/ACCEPTANCE.md). **Still open:** hands-on sessions in MPC 3, Ableton Live and Logic Pro (checklist in [MPC.md](Documentation/MPC.md)), notarization. pluginval strictness 10 passes on the VST3 and AU. See [RELEASE_REDTEAM.md](Documentation/RELEASE_REDTEAM.md).

| Feature | |
|---|---|
| Sample library | **Library** button: sections of your own folders indexed in place (51k files in 2.7 s); 18 sample types, BPM and key read from names; search, type and pack filters, preview, load; 16-pad kit builder with **Auto kit** (MPC order, same pack) and **Kit -> pads**. See [Documentation/LIBRARY.md](Documentation/LIBRARY.md) |
| Key Bank | Drop 1,000+ files or folders: each is analysed for its key (name, then a clear note, then audio; drums get no key) and copied into `~/Music/NEURO MPC/Key Bank/<key>/`. Library key filter + **Fits key** (relative key, scale notes). See [Documentation/KEY_BANK.md](Documentation/KEY_BANK.md) |
| Sample import | WAV/AIFF/FLAC/OGG/MP3 via JUCE + CoreAudio; drag-and-drop or Load; mono and stereo (first 2 ch); ≤200M floats |
| Waveform | Multiresolution peaks (AudioThumbnail), zoom (wheel/pinch around the cursor), horizontal pan, live playhead |
| Slicing | Double-click to split, drag a marker to move, right-click a marker to remove; Auto-Slice (transients, sensitivity slider); Grid 4–64; Clear |
| Playback | 32-voice polyphony with oldest-voice stealing; slice *n* = MIDI note 36+*n*−1 (C1 = pad 1); velocity; One-Shot / Gate; attack/release; smoothed gain; sample-rate conversion |
| Pads | 128 pads in banks A–H (up to 128 slices, all playable); slice-by-id assignment (follow slices or custom), MIDI note + learn, layering, choke groups, level/tune/velocity sensitivity, names and colours, copy/paste/duplicate. See [Documentation/PADS.md](Documentation/PADS.md) |
| State & presets | 72 frozen automation IDs; versioned state (v1 migrates; corrupt data is rejected safely); missing samples keep their slices and can be relinked by file or folder search; presets in ~/Library/Audio/Presets. See [Documentation/STATE_AND_AUTOMATION.md](Documentation/STATE_AND_AUTOMATION.md) |
| Time-stretch | Per-slice ratio ×0.25–×4 with pitch preserved (Signalsmith Stretch), target duration, ×0.5/×2/1:1, Apply to all, per-slice Preserve transients, background rendering + LRU cache. See [Documentation/TIME_STRETCHING.md](Documentation/TIME_STRETCHING.md) |
| Pitch, key & chords | YIN pitch per slice and per sample with confidence and a polyphony check; key per sample and per slice (chroma with overtone subtraction, bgate profiles) that reports uncertainty honestly; chord names per slice (16 types, inversions). The detected key sets the **song key** on load (lockable; from the stems after a split). **Play In** moves every musical slice to another key, keeping length. See [Documentation/PITCH_ANALYSIS.md](Documentation/PITCH_ANALYSIS.md) |
| Chords | **CHORD tab.** *Harmonize*: every pitched slice plays the song key's chord on its note (drums stay single). *Chord pads*: pads 1–8 of a bank are the key's chords I–VII + octave, pads 9–16 the same one shape richer. 7 shapes (triad, 7th, 9th, sus2, sus4, power, 7sus4), Close / Drop 2 / Wide voicing, strum, keep-length or resample. **Timbre chords**: each chord tone from a different slice. **Theory brain**: next-chord suggestions, progressions by mood → SEQ, chord MIDI out. See [Documentation/CHORDS.md](Documentation/CHORDS.md) |
| Chromatic pitch | Per-slice ±24 st (12-note selector, octave, fine), Resample or Keep-length mode; global transpose, fine tune, pitch bend (range 0–24), pitch LFO (5 shapes, phase, host-tempo sync); Keys mode plays a slice chromatically from its detected or manual root, with scale snapping. See [Documentation/PITCH_SHIFTING.md](Documentation/PITCH_SHIFTING.md) |
| Arpeggiator | 10 directions, 1/1–1/32 with triplets, gate, octaves, MPC swing, probability, repeats, latch, retrigger, seeded randomness; locked to host PPQ or free-running from the key press; note-offs in samples (no stuck notes on loops). Generative: 16-step rhythm pattern with accents/ratchets and Euclid, inspectable Arpeggio Grammar rules with presets, Phrase Memory with seeded variation, humanise, gesture XY pad. See [Documentation/ARPEGGIATOR.md](Documentation/ARPEGGIATOR.md) |
| Step sequencer | 16 patterns × 16 lanes, per-lane length (polymeter) and mute, per-step velocity/gate/probability/ratchet/microtiming/pitch, swing, host-transport or free-running; stateless deterministic timing. Advanced: trig conditions (A:B, first, fill, previous), transformations with undo/redo, Pattern Genome recombination, seeded Mutation with A/B compare, Phrase Weaving. See [Documentation/SEQUENCER.md](Documentation/SEQUENCER.md) |
| MIDI mapping | MIDI Learn for every control (234, enforced by test); parameter mappings work with the editor closed; hardware pads follow pad banks A–H via a learned pad layout; measured Akai MPK mini mk2 template. See [Documentation/MIDI_MAPPING.md](Documentation/MIDI_MAPPING.md) |
| Kit intelligence | Sound fingerprints + drum classes (kick, snare, hats, toms, crash, ride…) with a timbre map; **Timbre-Addressed Sequencing** (patterns re-orchestrate on any kit); **Loop Deconstructor** (loop → one lane per kit piece, groove kept); **Extract drums (AI)** (Demucs, in-process: full song → drum stem); **Split stems (AI)** (full song → Drums, Bass, Vocals, Other WAVs, plus layer 2: Vocals, Drums, Lows, Mids); **Separate drums** (NMF: mixed loop → isolated Kick/Snare/Cymbals stems + lanes; **teach the kit** with example hits); **12 outputs** (one per class) for mixing; **Chord-Lock** (tonal slices follow your chord). See [Documentation/KIT.md](Documentation/KIT.md) |
| CHOP + Note Repeat | MPC-style **CHOP** tab: chop modes (transients / grid / kit / manual), magnetic snap, crosshair and keys (Del, arrows, Space), Kit → pads, 16 Levels. **Note Repeat** 1 bar … 1/128 with gate (glitch), swing, latch, Repeat XY pad. See [Documentation/CHOP.md](Documentation/CHOP.md) |
| Skins | The look follows the mode: **NEON 2K5** (sampling), **3842** (sequencing), **GOLD** (pads), with animated edge lighting and underlit controls, or pick one |
| Rig link (experimental) | Runs in unison with **GW-1** (synth) and **KAOSS NEXUS** (XY effect): sequencer lanes play GW-1 (**Out: MIDI ch N**), virtual MIDI port **Neuro Sampler Suite** (lanes + clock), shared MIDI clock. See [Documentation/GMNI_LINK.md](Documentation/GMNI_LINK.md) |
| MPC sync (experimental, untested on real MPC gear) | Designed to run inside MPC 3 software (host sync), and next to MPC hardware over **MIDI clock**: follows Start/Continue/Stop/Song Position/tempo sample-accurately, or sends clock. See [Documentation/MPC.md](Documentation/MPC.md) |
| Real-time safety | No locks, file I/O or allocation on the audio thread. Samples and slices reach the audio thread through `RtShared` (hazard-pointer handoff); UI note input goes through a lock-free FIFO |

**Validation:**
- `auval` passes.
- About 340 automated checks pass (`ctest`). Most assert on rendered audio, with exact sample timing, levels, pitch, determinism and robustness.
- A clean checkout builds and passes.
- CI: `.github/workflows/ci.yml`.

**Performance:** the worst case measured, 32 voices plus pitch LFO, a 16-lane 1/32 sequencer with ratchets, and the arpeggiator, uses about 0.4% of one Apple Silicon core.

## Documentation
| | |
|---|---|
| [ARCHITECTURE](Documentation/ARCHITECTURE.md) | threads, ownership, block processing, modules |
| [BUILD](Documentation/BUILD.md) · [TESTING](Documentation/TESTING.md) · [ACCEPTANCE](Documentation/ACCEPTANCE.md) | build, test and release status |
| [TIME_STRETCHING](Documentation/TIME_STRETCHING.md) · [PITCH_ANALYSIS](Documentation/PITCH_ANALYSIS.md) · [PITCH_SHIFTING](Documentation/PITCH_SHIFTING.md) | DSP, with measured results |
| [PADS](Documentation/PADS.md) · [CHORDS](Documentation/CHORDS.md) · [LIBRARY](Documentation/LIBRARY.md) · [ARPEGGIATOR](Documentation/ARPEGGIATOR.md) · [SEQUENCER](Documentation/SEQUENCER.md) · [KIT](Documentation/KIT.md) | performance features |
| [MPC](Documentation/MPC.md) · [RELEASE_REDTEAM](Documentation/RELEASE_REDTEAM.md) · [SPRINT_MVP](Documentation/SPRINT_MVP.md) | MPC sync, release review, MVP sprint |
| [STATE_AND_AUTOMATION](Documentation/STATE_AND_AUTOMATION.md) · [MIDI_MAPPING](Documentation/MIDI_MAPPING.md) · [LICENSES](Documentation/LICENSES.md) | parameters, state, presets, MIDI learn, licences |
| [CONTRIBUTING](CONTRIBUTING.md) · [CHANGELOG](CHANGELOG.md) · [SECURITY](SECURITY.md) | project |

## Build

```sh
Scripts/build.sh            # fetch JUCE, build, install plugins, run tests, run auval
# or, using an existing JUCE checkout:
cmake -S . -B build -G Xcode -DJUCE_PATH=/path/to/JUCE && cmake --build build --config Release
```

Builds are installed to `~/Library/Audio/Plug-Ins/{VST3,Components}`. The Standalone app is at `build/NEURO_MPC_artefacts/Release/Standalone/`.

## Layout

```
Source/Core/    JUCE-free model + logic: slices, analysis, scales, pads, arpeggiator, sequencer, pattern tools, RtShared (unit-tested)
Source/Audio/   SampleData, VoiceEngine
Source/DSP/     TimeStretch, Analysis, BackgroundWorker (coalescing job thread)
ThirdParty/     vendored MIT header libraries (Documentation/LICENSES.md)
Source/UI/      WaveformView, SeqGrid, GesturePad
Source/Plugin*  processor (params, MIDI, state) and editor
Tests/          CoreTests (pure C++), EngineTests (headless processor integration)
```

## License

AGPL-3.0. JUCE 9's open-source licence is AGPLv3, so any distributed build that uses it must also be AGPLv3 unless it is built under a commercial JUCE licence. See `LICENSE`.
