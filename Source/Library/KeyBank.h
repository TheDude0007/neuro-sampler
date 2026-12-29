#pragma once

#include "../Core/KeyBank.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <map>
#include <mutex>

// The Key Bank: drop any number of audio files (or folders) and each one is analysed for its key and copied into
// ~/Music/NEURO MPC/Key Bank/<group>/ ("C minor", "F# note", "No key"). The originals are never touched. The bank is a
// section of the sample library, so it is browsed, previewed, filtered by key and used for kits like any other.
// One shared instance per process (juce::SharedResourcePointer).
namespace neuro
{

// What the bank knows of one of its files. The type is kept because the bank folder ("C minor") no longer says "808s".
struct BankRow
{
    BankKey key;
    SampleType type = SampleType::other;
};

class KeyBank : private juce::Thread
{
public:
    KeyBank();
    ~KeyBank() override;

    static juce::File bankFolder(); // ~/Music/NEURO MPC/Key Bank
    static juce::File indexFile();  // ~/Library/Application Support/NEURO MPC/Key Bank.tsv
    static constexpr const char* sectionName = "Key Bank";

    // Bank file path -> key and type, as last written (read by the library scan).
    static std::map<juce::String, BankRow> loadIndex();

    // Analyse one file: its name and up to 60 s of audio. False if it can't be read.
    static bool analyse (const juce::File&, juce::AudioFormatManager&, BankKey& key, SampleInfo& info);

    // Files and folders (searched recursively); non-audio files are skipped. Adds to a running import.
    void importFiles (const juce::StringArray& paths);
    void cancel();

    bool isImporting() const noexcept { return isThreadRunning(); }
    int getDone() const noexcept { return done.load(); }
    int getTotal() const noexcept { return total.load(); }
    int getFailed() const noexcept { return failed.load(); }
    int getVersion() const noexcept { return version.load(); } // changes when an import finishes
    juce::StringArray getFailedFiles() const { const std::scoped_lock l (lock); return failedFiles; } // of this import

    // For tests: a bank somewhere else (folder + index), and wait for the import.
    void setLocationForTest (const juce::File& folder, const juce::File& index);
    bool waitForImport (int timeoutMs);

private:
    void run() override;
    void importQueue();
    juce::File importOne (const juce::File& source, juce::AudioFormatManager&);
    void saveIndex();
    juce::File folderNow() const;
    juce::File indexNow() const;

    mutable std::mutex lock;
    juce::Array<juce::File> queue;
    bool working = false; // an import is running and will still look at the queue (guarded by lock)
    std::map<juce::String, BankRow> index;
    juce::File testFolder, testIndex;
    juce::StringArray failedFiles;
    std::atomic<int> done { 0 }, total { 0 }, failed { 0 }, version { 0 };
};

} // namespace neuro
