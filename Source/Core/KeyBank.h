#pragma once

#include "KeyDetector.h"
#include "PitchDetector.h"
#include "SampleCategory.h"
#include <algorithm>
#include <string>

// Key Bank (v1.15): what key a dropped sample belongs to, from its name and its audio, so samples in one key group
// together. Pure functions (no JUCE) so the decision is unit-tested.
namespace neuro
{

struct BankKey
{
    enum class Kind { none, key, note };
    enum class Source { name, audio };

    Kind kind = Kind::none;
    int pc = -1;          // tonic (key) or pitch class (note)
    bool minor = false;   // keys only
    bool guess = false;   // audio key with weak evidence (detector said uncertain)
    Source source = Source::audio;

    bool operator== (const BankKey&) const = default;
};

// Unpitched drum one-shots: a key or note read from their audio is noise, so only their name can give them one.
inline bool isUnpitchedType (SampleType t) noexcept
{
    using T = SampleType;
    return t == T::snare || t == T::clap || t == T::rim || t == T::closedHat || t == T::openHat || t == T::cymbal || t == T::perc;
}

// Instruments that play one note: their "key" is that note.
inline bool isOneNoteType (SampleType t) noexcept
{
    return t == SampleType::bass808 || t == SampleType::kick || t == SampleType::tom;
}

// Drum loops: a name with "loop" and no instrument word is read as a drum loop, so a melodic "loop 3" lands here too.
// Their audio key counts only when the detector is sure.
inline bool isDrumLoopType (SampleType t) noexcept
{
    using T = SampleType;
    return t == T::drumLoop || t == T::breakLoop || t == T::hatLoop || t == T::percLoop;
}

// Order of trust (Documentation/KEY_BANK.md):
// 1. a key with its mode in the name ("Bmin", "F# Major"): 11/11 right on the labelled loops, audio alone 6/11;
// 2. one clear note (YIN pitched): an 808, a tuned kick, a single-note stab. Its note is its "key";
// 3. a note in the name ("808 (C)");
// 4. the audio key (bgate chroma); uncertain counts as a guess, but not on drums;
// 5. no key.
inline BankKey decideBankKey (const SampleInfo& named, const KeyEstimate& key, const PitchEstimate& pitch)
{
    BankKey b;

    if (named.keyPc >= 0 && named.keyNamed)
        return { BankKey::Kind::key, named.keyPc, named.minor, false, BankKey::Source::name };

    const auto unpitched = isUnpitchedType (named.type);
    const auto drumLoop = isDrumLoopType (named.type);

    if (! unpitched && ! drumLoop && pitch.status == PitchEstimate::Status::pitched && ! pitch.ambiguous)
        return { BankKey::Kind::note, ((pitch.nearestNote() % 12) + 12) % 12, false, false, BankKey::Source::audio };

    if (named.keyPc >= 0)
        return { BankKey::Kind::note, named.keyPc, false, false, BankKey::Source::name };

    // One-note instruments (808s, kicks, toms) are a note, never a key: when YIN isn't sure (sub fundamentals, pitch
    // glides), take the strongest pitch class of the bass chroma, as a guess.
    if (isOneNoteType (named.type))
    {
        if (key.status == KeyEstimate::Status::unavailable)
            return b;

        const auto& bass = key.bassChroma;
        const auto best = (int) (std::max_element (bass.begin(), bass.end()) - bass.begin());
        return bass[(size_t) best] > 0.0f ? BankKey { BankKey::Kind::note, best, false, true, BankKey::Source::audio } : b;
    }

    if (unpitched || key.status == KeyEstimate::Status::unavailable || (drumLoop && key.status != KeyEstimate::Status::key))
        return b;

    return { BankKey::Kind::key, key.candidates[0].tonic, key.candidates[0].minor, key.status != KeyEstimate::Status::key,
             BankKey::Source::audio };
}

// "C minor", "F# major", "A note", "No key": the group (and the Key Bank folder) a sample goes in.
inline std::string bankGroupName (const BankKey& b)
{
    if (b.kind == BankKey::Kind::none || b.pc < 0)
        return "No key";

    return std::string (pitchClassName (b.pc)) + (b.kind == BankKey::Kind::note ? " note" : b.minor ? " minor" : " major");
}

// Sort order of groups: C major, C minor, C note, C# major ... B note, then No key.
inline int bankGroupOrder (const BankKey& b) noexcept
{
    if (b.kind == BankKey::Kind::none || b.pc < 0)
        return 1000;

    return b.pc * 3 + (b.kind == BankKey::Kind::note ? 2 : b.minor ? 1 : 0);
}

// Does a sample in `s` fit a song in key `song` (a key)? Same key, its relative major/minor, or a note in its scale.
inline bool bankKeyFits (const BankKey& s, const BankKey& song)
{
    if (song.kind != BankKey::Kind::key || s.kind == BankKey::Kind::none)
        return false;

    if (s.kind == BankKey::Kind::key)
    {
        if (s.pc == song.pc && s.minor == song.minor)
            return true;

        const auto relative = song.minor ? (song.pc + 3) % 12 : (song.pc + 9) % 12;
        return s.minor != song.minor && s.pc == relative;
    }

    // Note: is it in the song's natural major / minor scale?
    static constexpr int majorSteps[7] { 0, 2, 4, 5, 7, 9, 11 }, minorSteps[7] { 0, 2, 3, 5, 7, 8, 10 };
    const auto* steps = song.minor ? minorSteps : majorSteps;

    for (int i = 0; i < 7; ++i)
        if ((song.pc + steps[i]) % 12 == s.pc)
            return true;

    return false;
}

} // namespace neuro
