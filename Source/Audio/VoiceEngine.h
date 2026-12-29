#pragma once

#include "SampleData.h"
#include "../Core/Harmony.h"
#include "../Core/PadBank.h"
#include "../Core/Scales.h"
#include "../Core/SliceSet.h"
#include "../Core/Timbre.h"
#include "../DSP/TimeStretch.h"
#include <array>
#include <atomic>

namespace neuro
{

struct VoiceParams
{
    float attackMs = 1.0f;
    float releaseMs = 30.0f;
    bool oneShot = true;           // one-shot ignores note-off; gate releases on note-off

    // Keyboard mode plays one slice chromatically: note - keyboardRoot semitones (after scale snapping).
    bool keyboardMode = false;
    int keyboardSlice = 0;
    float keyboardRoot = 60.0f;    // fractional, so a detuned sample plays in tune
    uint16_t scaleMask = 0xFFF;
    int scaleRoot = 0;

    // Chord-Lock: tonal slices retune to the nearest tone of the held chord (pitch-class mask; 0 = no chord).
    int chordMode = 0;            // 0 off, 1 resample, 2 keep length (renders, resample while pending)
    uint16_t chordMask = 0;

    // Key change ("Play in"): musical slices (or all) move by keyShift semitones, keeping their length unless resampling.
    int keyShift = 0;
    bool keyShiftKeepLength = true;
    bool keyShiftAll = false;

    // Chords from the song key (scaleMask / scaleRoot): 0 off, 1 Harmonize (each pitched slice plays the key's chord
    // on its note), 2 Chord pads (pads 1-8 / 9-16 of a bank: degrees I .. VII + octave; the keyboard slice sounds).
    int chordPads = 0;
    ChordShape chordShape = ChordShape::triad;
    ChordVoicing chordVoicing = ChordVoicing::close;
    bool chordKeepLength = true;
    int strumSamples = 0;                    // delay between voices, upwards
    std::array<int, 4> voiceSliceIds {};     // timbre chords: slice id per voice slot (root, 3rd, 5th, 7th/9th); 0 = same

    // Tempo Lock (default on): slices follow the song tempo and the global Transpose is a keep-length (pitch-only) shift.
    TempoLock tempoLock;
};

// Chord-Lock: semitones to move `midi` to the nearest pitch class in `mask` (0 when the mask is empty).
inline float chordLockOffset (float midi, uint16_t mask) noexcept
{
    if ((mask & 0xFFF) == 0)
        return 0.0f;

    auto best = 0.0f, bestDistance = 1.0e9f;

    for (int d = -7; d <= 7; ++d)
    {
        const auto note = (int) std::lround (midi) + d;

        if ((mask >> (((note % 12) + 12) % 12)) & 1u)
            if (const auto distance = std::abs ((float) note - midi); distance < bestDistance)
            {
                bestDistance = distance;
                best = (float) note - midi;
            }
    }

    return best;
}

// Slices that Chord-Lock may retune: a known root and not a drum.
inline bool chordLockEligible (const SliceDefinition& s) noexcept
{
    const auto cls = s.effectiveClass();
    return (s.rootNote >= 0.0f || s.detectedRoot >= 0.0f) && (cls < 0 || cls == (int) DrumClass::tonal);
}

// Slices a key change moves: musical ones (a clear note or chord, tonal class, a set root, or not analysed yet), or all.
inline bool keyShiftEligible (const SliceDefinition& s, bool all) noexcept
{
    const auto cls = s.effectiveClass();
    return all || s.detectedHarmonic || s.rootNote >= 0.0f || cls < 0 || cls == (int) DrumClass::tonal;
}

// Where voices render: each drum class can have its own output (nullptr = main) and level.
struct OutputBuses
{
    juce::AudioBuffer<float>* main = nullptr;
    std::array<juce::AudioBuffer<float>*, numDrumClasses> classes {};
    std::array<float, numDrumClasses> levels;

    OutputBuses() { levels.fill (1.0f); }
};

// Fixed-size polyphonic slice player. All methods except getPlayhead() are audio-thread only.
class VoiceEngine
{
public:
    static constexpr int maxVoices = 32;
    static constexpr int fadeVoices = 8;    // spare slots where stolen voices fade out
    static constexpr int baseNote = 0;      // pad mode without a pad map: C-2 (note 0, lowest key) -> slice 1
    static constexpr float chokeMs = 5.0f;  // fade applied to choked and stolen voices

    void prepare (double hostSampleRate) noexcept;
    // Routes a note: keyboard mode -> the keyboard slice; pad mode -> every pad on that note (layers), or note n -> slice n without pads.
    // pitchOffset (semitones) is added on top (e.g. a sequencer step's pitch).
    void noteOn (int note, float velocity, const SampleData&, const SliceSet&, const StretchBank*, const PadMap*,
                 const VoiceParams&, float pitchOffset = 0.0f) noexcept;

    // Starts one slice. noteTag is matched by noteOff (gate mode). Uses the slice's render from the bank when it needs
    // one and it is ready, otherwise the original region.
    // chordVoice: voiceShift is the voice's final shift from the chord engine (key change included; no Chord-Lock),
    // rendered keep-length in whole semitones when chordKeepLength. delaySamples: the voice starts that much later (strum).
    void playSlice (int sliceIndex, int noteTag, float level, float pitchOffset, int chokeGroup, const SampleData&,
                    const SliceSet&, const StretchBank*, const VoiceParams&, float voiceShift = 0.0f, bool chordVoice = false,
                    int delaySamples = 0) noexcept;

    // Any thread: the last chord played (DiatonicChord degree/root/shape packed by packChord), or -1.
    int getLastChord() const noexcept { return lastChord.load (std::memory_order_relaxed); }
    // Audio thread: the notes of the chord started by the last noteOn (MIDI chord out), cleared by the caller.
    struct ChordNotes { int count = 0; std::array<int, DiatonicChord::maxTones> notes {}; };
    ChordNotes lastChordNotes;
    static int packChord (const DiatonicChord& c, ChordShape shape) noexcept { return c.rootPc() | (c.degree << 4) | ((int) shape << 8); }
    void noteOff (int note) noexcept;
    void killAll() noexcept;
    // Stops voices reading renders that are no longer in the published bank (they may be freed).
    void dropVoicesNotIn (const StretchBank*, const juce::AudioBuffer<float>* sampleBuffer) noexcept;
    // modSemitones: per-sample global pitch offset (transpose, bend, LFO) applied to every voice by resampling.
    void render (const OutputBuses& out, int startSample, int numSamples, const float* modSemitones) noexcept;

    // Chords: false when the slice can't be harmonised (no known pitch, or a drum), so it plays as itself.
    bool playChord (int sourceIndex, int noteTag, float level, float pitchOffset, int chokeGroup, int padIndex, const SampleData&,
                    const SliceSet&, const StretchBank*, const VoiceParams&) noexcept;

    // Any thread: original-sample position of the most recently started active voice, or -1.
    int64_t getPlayhead() const noexcept { return playhead.load (std::memory_order_relaxed); }

private:
    struct Voice
    {
        bool active = false, releasing = false;
        int note = -1;
        const juce::AudioBuffer<float>* src = nullptr;
        int64_t displayOffset = 0; // maps pos back to original-sample coordinates for the playhead
        double displayScale = 1.0;
        int64_t start = 0, end = 0;
        double pos = 0.0, baseRate = 1.0; // baseRate is negative for reverse playback
        float gain = 0.0f, env = 0.0f, attackStep = 1.0f, releaseStep = 1.0f;
        int chokeGroup = 0;
        int drumClass = -1;
        int delay = 0;      // samples of silence before it starts (strum)
        uint64_t order = 0;
    };

    std::array<Voice, maxVoices + fadeVoices> voices; // the last fadeVoices only ever fade out
    double hostRate = 44100.0;
    uint64_t counter = 0;
    std::atomic<int64_t> playhead { -1 };
    std::atomic<int> lastChord { -1 };
};

} // namespace neuro
