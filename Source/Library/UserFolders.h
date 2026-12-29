#pragma once

#include <juce_core/juce_core.h>
#include <pwd.h>
#include <unistd.h>

// The user's real folders. In a sandboxed host (Logic Pro 13) NSHomeDirectory, and so JUCE's userHomeDirectory and
// "~/Library", is the host's private container (~/Library/Containers/<host>/Data): the library, Key Bank index, AI
// models and presets would all look empty there. The account record always has the real home. A host
// whose sandbox doesn't allow the real home keeps the container.
namespace neuro
{

inline juce::File userHome()
{
    static const juce::File home = []
    {
        const auto fallback = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        passwd record {}, *found = nullptr;
        char buffer[4096];

        if (getpwuid_r (getuid(), &record, buffer, sizeof (buffer), &found) != 0 || found == nullptr || found->pw_dir == nullptr)
            return fallback;

        const auto real = juce::String::fromUTF8 (found->pw_dir);

        if (! juce::File::isAbsolutePath (real)
            || access ((real + "/Library/Application Support").toRawUTF8(), R_OK | W_OK | X_OK) != 0)
            return fallback;

        return juce::File (real);
    }();
    return home;
}

inline juce::File userMusicFolder()      { return userHome().getChildFile ("Music"); }
inline juce::File userDataFolder()       { return userHome().getChildFile ("Library/Application Support/NEURO MPC"); }

} // namespace neuro
