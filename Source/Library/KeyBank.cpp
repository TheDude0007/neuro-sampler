#include "KeyBank.h"
#include "SampleLibrary.h"
#include "UserFolders.h"
#include <thread>

namespace neuro
{

KeyBank::KeyBank() : juce::Thread ("Neuro key bank")
{
    index = loadIndex();
}

KeyBank::~KeyBank()
{
    cancel();
}

juce::File KeyBank::bankFolder()
{
    return userMusicFolder().getChildFile ("NEURO MPC/Key Bank");
}

juce::File KeyBank::indexFile()
{
    return SampleLibrary::folder().getChildFile ("Key Bank.tsv");
}

juce::File KeyBank::folderNow() const { const std::scoped_lock l (lock); return testFolder == juce::File() ? bankFolder() : testFolder; }
juce::File KeyBank::indexNow() const  { const std::scoped_lock l (lock); return testIndex == juce::File() ? indexFile() : testIndex; }

void KeyBank::setLocationForTest (const juce::File& f, const juce::File& i)
{
    cancel();
    const std::scoped_lock l (lock);
    testFolder = f;
    testIndex = i;
    index.clear();
}

// One line per bank file: path, kind (0 none, 1 key, 2 note), pitch class, minor, guess, source (0 name, 1 audio), type.
static std::map<juce::String, BankRow> parseIndex (const juce::File& file)
{
    std::map<juce::String, BankRow> out;
    juce::StringArray lines;
    lines.addLines (file.loadFileAsString());

    for (const auto& line : lines)
    {
        const auto f = juce::StringArray::fromTokens (line, "\t", "");

        if (f.size() < 6)
            continue;

        BankKey k;
        k.kind = (BankKey::Kind) juce::jlimit (0, 2, f[1].getIntValue());
        k.pc = juce::jlimit (-1, 11, f[2].getIntValue());
        k.minor = f[3].getIntValue() != 0;
        k.guess = f[4].getIntValue() != 0;
        k.source = f[5].getIntValue() == 0 ? BankKey::Source::name : BankKey::Source::audio;
        out[f[0]] = { k, (SampleType) juce::jlimit (0, numSampleTypes - 1, f.size() > 6 ? f[6].getIntValue() : (int) SampleType::other) };
    }

    return out;
}

std::map<juce::String, BankRow> KeyBank::loadIndex()
{
    return parseIndex (indexFile());
}

void KeyBank::saveIndex()
{
    juce::MemoryOutputStream out;
    {
        const std::scoped_lock l (lock);

        for (const auto& [path, row] : index)
        {
            const auto& k = row.key;
            out << path << '\t' << (int) k.kind << '\t' << k.pc << '\t' << (k.minor ? 1 : 0) << '\t' << (k.guess ? 1 : 0) << '\t'
                << (k.source == BankKey::Source::name ? 0 : 1) << '\t' << (int) row.type << '\n';
        }
    }

    const auto file = indexNow();
    file.getParentDirectory().createDirectory();
    file.replaceWithData (out.getData(), out.getDataSize());
}

bool KeyBank::analyse (const juce::File& file, juce::AudioFormatManager& formats, BankKey& key, SampleInfo& info)
{
    std::vector<std::string> folders;
    if (file.getParentDirectory().exists())
        folders.push_back (file.getParentDirectory().getFileName().toStdString());

    info = classifySample (file.getFileNameWithoutExtension().toStdString(), folders);

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
        return false;

    const auto sr = reader->sampleRate;
    const auto n = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (60.0 * sr));
    const auto channels = (int) juce::jlimit (1u, 2u, reader->numChannels);
    juce::AudioBuffer<float> audio (channels, n);

    if (! reader->read (&audio, 0, n, 0, true, channels > 1))
        return false;

    const auto keyEstimate = detectKey (audio.getArrayOfReadPointers(), channels, n, sr, 60.0);
    const auto pitch = detectPitch (audio.getArrayOfReadPointers(), channels, n, sr, 25.0); // 808s go down to ~30 Hz
    key = decideBankKey (info, keyEstimate, pitch);
    return true;
}

void KeyBank::importFiles (const juce::StringArray& paths)
{
    bool start = false;
    {
        const std::scoped_lock l (lock);
        for (const auto& p : paths)
            queue.add (juce::File (p));

        start = ! working; // a running import picks the new files up itself
        working = true;
    }

    if (start)
    {
        waitForThreadToExit (-1); // the last import has nothing left to do but return
        done = 0;
        total = 0;
        failed = 0;
        {
            const std::scoped_lock l (lock);
            failedFiles.clear();
        }
        startThread (juce::Thread::Priority::low);
    }
}

void KeyBank::cancel()
{
    stopThread (10000);
    const std::scoped_lock l (lock);
    queue.clear();
    working = false;
}

bool KeyBank::waitForImport (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

    while (isThreadRunning())
    {
        if (juce::Time::getMillisecondCounter() > end)
            return false;

        juce::Thread::sleep (10);
    }

    return true;
}

juce::File KeyBank::importOne (const juce::File& source, juce::AudioFormatManager& formats)
{
    BankKey key;
    SampleInfo info;

    if (! analyse (source, formats, key, info))
        return {};

    const auto group = folderNow().getChildFile (juce::String (bankGroupName (key)));

    juce::File target;

    {
        // Analysis runs in parallel; choosing the name and copying don't, or workers would race to create the same
        // folder (mkdir of a parent another thread just made fails) or to claim the same file name.
        static std::mutex filing;
        const std::scoped_lock l (filing);
        group.createDirectory();

        if (! group.isDirectory())
            return {};

        // The same file dropped again lands on itself; a different file of the same name gets " (2)", " (3)"...
        target = group.getChildFile (source.getFileName());

        for (int i = 2; target.exists() && ! target.hasIdenticalContentTo (source); ++i)
            target = group.getChildFile (source.getFileNameWithoutExtension() + " (" + juce::String (i) + ")" + source.getFileExtension());

        if (source != target && ! target.exists() && ! source.copyFileTo (target))
            return {};
    }

    const std::scoped_lock l (lock);
    index[target.getFullPathName()] = { key, info.type };
    return target;
}

void KeyBank::run()
{
    while (! threadShouldExit())
    {
        importQueue();

        const std::scoped_lock l (lock);

        if (queue.isEmpty()) // decided under the lock: files added from here on start a new import
        {
            working = false;
            return;
        }
    }
}

void KeyBank::importQueue()
{
    while (! threadShouldExit())
    {
        juce::Array<juce::File> batch;
        {
            const std::scoped_lock l (lock);
            batch.swapWith (queue);
        }

        if (batch.isEmpty())
            break;

        // Expand folders here (a dropped folder may hold thousands of files), skipping what is already in the bank.
        const auto bank = folderNow();
        std::vector<juce::File> files;

        for (const auto& f : batch)
        {
            if (f.isDirectory())
            {
                for (const auto& item : juce::RangedDirectoryIterator (f, true, "*", juce::File::findFiles))
                    if (SampleLibrary::isAudioFile (item.getFile()) && ! item.getFile().isAChildOf (bank))
                        files.push_back (item.getFile());
            }
            else if (SampleLibrary::isAudioFile (f) && ! f.isAChildOf (bank))
            {
                files.push_back (f);
            }

            if (threadShouldExit())
                return;
        }

        total += (int) files.size();
        std::atomic<size_t> next { 0 };
        const auto workers = (int) juce::jlimit (1u, 8u, std::thread::hardware_concurrency() > 1 ? std::thread::hardware_concurrency() - 1 : 1u);
        std::vector<std::thread> pool;

        for (int w = 0; w < workers; ++w)
            pool.emplace_back ([&]
            {
                juce::AudioFormatManager formats;
                formats.registerBasicFormats();

                for (auto i = next++; i < files.size() && ! threadShouldExit(); i = next++)
                {
                    if (importOne (files[i], formats) == juce::File())
                    {
                        ++failed;
                        const std::scoped_lock l (lock);
                        failedFiles.add (files[i].getFullPathName());
                    }

                    ++done;
                }
            });

        for (auto& t : pool)
            t.join();

        saveIndex();
    }

    saveIndex();

    // The bank is a library section: make sure it exists and indexes the bank folder, then rescan it.
    if (folderNow() == bankFolder())
    {
        juce::SharedResourcePointer<SampleLibrary> library;
        const auto section = library->addSection (sectionName);
        library->addFolder (section, bankFolder()); // rescans
    }

    ++version;
}

} // namespace neuro
