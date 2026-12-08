// vckRtCheck : allocations memoire sur le thread audio, scenario par scenario (toute version).
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#define VCK_ALLOC_HOOK
#include "RtChecks.h"
#include <cstdio>

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    long total = 0;
    for (auto& r : rt::runAll())
    {
        std::printf ("  %-34s allocations %6ld   liberations %6ld\n", r.name, r.allocs, r.frees);
        total += r.allocs + r.frees;
    }
    std::printf (total == 0 ? "AUCUNE ALLOCATION SUR LE THREAD AUDIO\n" : "ALLOCATIONS SUR LE THREAD AUDIO : %ld\n", total);
    return total == 0 ? 0 : 1;
}
