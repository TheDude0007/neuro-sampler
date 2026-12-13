# Key Bank (v1.15)

Drop any number of audio files or folders (1,000+ is fine) and each one is analysed for its key and filed by key, so samples in the same key sit together.

## Adding samples
- **Drop** files or folders on the **Library** panel, or drop more than one file (or a folder) anywhere on the plugin. One file dropped on the plugin still loads it to slice, as before.
- **+ Files** (Library panel) picks files and folders with a file dialog.
- Folders are searched with all their subfolders. Anything that isn't WAV, AIFF, FLAC, MP3 or OGG is skipped (for example Ableton `.asd` files).
- Each sample is **copied** to `~/Music/NEURO MPC/Key Bank/<group>/`. The originals are never moved or changed. The key folders also work in Finder and in any DAW.
- Dropping the same file again doesn't duplicate it. A *different* file with the same name gets ` (2)`, ` (3)` and so on.
- Analysis runs in the background on up to 8 cores, and the status shows `Analysing 340 / 1000`. Measured: 1,001 test files in 2 s, and 1,000 real samples from producer packs in 13.5 s with 0 failures.
- When it finishes, the **Key Bank** section opens in the library, grouped by key.

## Groups
| Group | What goes in it |
|---|---|
| `C minor`, `F# major` ... | loops and melodic samples with a key |
| `G note`, `Bb note` ... | one-note samples: 808s, tuned kicks, toms, single stabs |
| `No key` | snares, claps, hats, cymbals, percussion, and drum loops with no clear key |

## How the key is decided (`Source/Core/KeyBank.h`, `decideBankKey`)
Sources in order of trust:
1. **A key with its mode in the name**, for example `Bmin`, `F# Major`, `A MINOR`. On labelled loops this is right 11/11 times; audio alone gets 6/11.
2. **One clear note in the audio** (YIN, down to 25 Hz for 808s).
3. **A note in the name**, for example `808 (C)`.
4. **808s, kicks and toms:** the strongest bass pitch class, as a guess. They are always a note, never a key.
5. **The audio key** (bgate chroma). If the detector is unsure, the key is marked as a guess with `?` in the list. Drum loops get a key only when the detector is sure.
6. **Unpitched drums** (snare, clap, rim, hats, cymbal, percussion) get *No key* unless their name gives one.

Benchmark: on 63 of your 808s named with a note, with the name hidden, the audio finds the same note 59 times (94%). Three of the misses are a fifth off. Run it with `neuro_field_test notebench <files...>`.

## Browsing by key
- **Key filter** (every section, not only the Key Bank): All keys, any of the 24 keys, any single note, or No key.
- **Fits key:** with a key chosen, the list also shows its relative major/minor and the single notes in its scale. For example, A minor also shows C major and the A, B, C, D, E, F and G notes. This is what fits a beat in that key.
- In the Key Bank section, the list is grouped by key (C major, C minor, C note, C# major ...), with a line between groups. The **pack** filter there is the key folder.
- Preview, Load, -> Kit pad, Auto kit and Kit -> pads all work on the bank like any other section.

## Files
- `~/Music/NEURO MPC/Key Bank/`: the samples, in a folder per key.
- `~/Library/Application Support/NEURO MPC/Key Bank.tsv`: each bank file with its analysed key (path, kind, pitch class, minor, guess, source, type). The library scan reads it, so a bank file keeps its audio key and its type, even though the folder `C minor` no longer says `808s`.

## Tests
- `neuro_core_tests` `keyBankTests`: name over audio, 808 note, bracket note, drums with no key, group order, and what fits a key.
- `neuro_engine_tests`: imports 1,001 WAVs (a folder with a subfolder and a text file) in parallel. Checks the counts per key folder, that the originals are kept, the same-name rename, the index, and that dropping again adds nothing.
- `neuro_field_test keybank <bankDir> <files or folders...>`: imports into a scratch bank and prints the count per key and any failures.
