#pragma once
// Verifications temps reel de vck, communes a toutes les versions (API publique seulement) :
// on compte les allocations / liberations memoire faites PENDANT processBlock, dans des
// scenarios qui les declenchaient en 1.2.0 (audit P0 n° 1 a 5).
//
// Inclure ce fichier dans UN SEUL fichier .cpp par programme, avec VCK_ALLOC_HOOK defini :
// il remplace operator new / delete pour compter ce qui se passe sur le thread "audio".
#include <atomic>
#include <cstdlib>
#include <new>

namespace rt
{
    inline thread_local bool inAudio = false;
    inline std::atomic<long> allocs { 0 }, frees { 0 };
    struct AudioScope
    {
        AudioScope() { inAudio = true; }
        ~AudioScope() { inAudio = false; }
    };
}

#ifdef VCK_ALLOC_HOOK
 #if defined (__GLIBC__)
// Linux (glibc) : on compte aussi malloc / realloc / free, utilises par juce::HeapBlock
// (MidiBuffer, MidiMessage longs, Array...). Sur macOS / Windows, seul operator new est compte.
extern "C" void* __libc_malloc (std::size_t);
extern "C" void* __libc_calloc (std::size_t, std::size_t);
extern "C" void* __libc_realloc (void*, std::size_t);
extern "C" void  __libc_free (void*);
extern "C" void* malloc (std::size_t n) { if (rt::inAudio) ++rt::allocs; return __libc_malloc (n); }
extern "C" void* calloc (std::size_t a, std::size_t b) { if (rt::inAudio) ++rt::allocs; return __libc_calloc (a, b); }
extern "C" void* realloc (void* p, std::size_t n) { if (rt::inAudio) ++rt::allocs; return __libc_realloc (p, n); }
extern "C" void  free (void* p) { if (p != nullptr && rt::inAudio) ++rt::frees; __libc_free (p); }
  #define VCK_RT_MALLOC(n) __libc_malloc (n)
  #define VCK_RT_FREE(p) __libc_free (p)
 #else
  #define VCK_RT_MALLOC(n) std::malloc (n)
  #define VCK_RT_FREE(p) std::free (p)
 #endif
void* operator new (std::size_t n)
{
    if (rt::inAudio) ++rt::allocs;
    if (void* p = VCK_RT_MALLOC (n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[] (std::size_t n) { return operator new (n); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept { if (rt::inAudio) ++rt::allocs; return VCK_RT_MALLOC (n ? n : 1); }
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept { if (rt::inAudio) ++rt::allocs; return VCK_RT_MALLOC (n ? n : 1); }
void operator delete (void* p) noexcept { if (p != nullptr && rt::inAudio) ++rt::frees; VCK_RT_FREE (p); }
void operator delete[] (void* p) noexcept { operator delete (p); }
void operator delete (void* p, std::size_t) noexcept { operator delete (p); }
void operator delete[] (void* p, std::size_t) noexcept { operator delete (p); }
#endif

namespace rt
{
    struct PlayHead : juce::AudioPlayHead
    {
        double bpm = 120, ppq = 0; bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing);
            return p;
        }
    };

    inline void set (VckProcessor& p, const char* id, float v)
    {
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id)))
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    }

    struct Result { const char* name; long allocs, frees; };

    // Scenarios : chacun sur un processeur neuf (48 kHz, blocs de 64), lourd (64 bandes, doubleur 4 voix)
    template <typename Fn>
    inline Result scenario (const char* name, int blocks, Fn&& perBlock, bool bypassedPath = false, bool startNoLatency = false)
    {
        const double fs = 48000.0; const int B = 64;
        VckProcessor p;
        if (startNoLatency) set (p, "noLatency", 1.f);
        p.setPlayConfigDetails (2, 2, fs, B);
        p.prepareToPlay (fs, B);
        PlayHead ph; p.setPlayHead (&ph);
        set (p, "source", 0); set (p, "bands", 6); set (p, "dblVoices", 2); set (p, "reverb", 0.3f); set (p, "delayMix", 0.2f);
        juce::AudioBuffer<float> buf (4, B);
        juce::MidiBuffer midi;
        midi.ensureSize (8192);
        juce::Random rng (7);
        long a0 = 0, f0 = 0;
        for (int b = 0; b < blocks; ++b)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < B; ++i) buf.setSample (c, i, 0.3f * std::sin (0.05f * (float) (b * B + i)) + 0.01f * (rng.nextFloat() - 0.5f));
            midi.clear();
            perBlock (p, b, midi, rng);   // "thread message" : hors du comptage
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, B);
            const long a = allocs.load(), f = frees.load();
            {
                AudioScope s;
                if (bypassedPath) p.processBlockBypassed (view, midi);
                else p.processBlock (view, midi);
            }
            a0 += allocs.load() - a; f0 += frees.load() - f;
            ph.ppq += B / fs * ph.bpm / 60.0;
        }
        p.setPlayHead (nullptr);
        return { name, a0, f0 };
    }

    inline vck::Clip makeClip (int notes, double lenBeats)
    {
        vck::Clip c; c.name = "rt"; c.lengthBeats = lenBeats;
        for (int k = 0; k < notes; ++k) c.notes.push_back ({ std::fmod (k * 0.125, lenBeats - 0.25), 0.2, 48 + (k * 5) % 24, 0.8f, false });
        return c;
    }

    inline std::vector<Result> runAll()
    {
        std::vector<Result> r;
        r.push_back (scenario ("bascule NO LATENCY", 400, [] (VckProcessor& p, int b, juce::MidiBuffer&, juce::Random&)
                              { if (b % 40 == 20) set (p, "noLatency", (b / 40) % 2 == 0 ? 1.f : 0.f); }));
        r.push_back (scenario ("NO LATENCY au depart puis HQ", 400, [] (VckProcessor& p, int b, juce::MidiBuffer&, juce::Random&)
                              { if (b % 40 == 20) set (p, "noLatency", (b / 40) % 2 == 0 ? 0.f : 1.f); }, false, true));
        r.push_back (scenario ("file MIDI (notes, bend, sysex)", 400, [] (VckProcessor&, int b, juce::MidiBuffer& m, juce::Random& rng)
                              {
                                  for (int k = 0; k < 8; ++k)
                                  {
                                      const int nt = 40 + rng.nextInt (40);
                                      m.addEvent (juce::MidiMessage::noteOn (1, nt, 0.8f), k * 7);
                                      m.addEvent (juce::MidiMessage::noteOff (1, nt), k * 7 + 3);
                                  }
                                  m.addEvent (juce::MidiMessage::pitchWheel (1, 8192 + (b % 64) * 64), 5);
                                  juce::uint8 sx[64] {}; m.addEvent (juce::MidiMessage::createSysExMessage (sx, 64), 9);
                              }));
        r.push_back (scenario ("clip edite pendant la lecture", 400, [] (VckProcessor& p, int b, juce::MidiBuffer&, juce::Random&)
                              { if (b % 5 == 0) p.setClip (makeClip (10 + (b * 7) % 300, 4.0)); }));
        r.push_back (scenario ("SHARP / LOW / HIGH / bandes", 400, [] (VckProcessor& p, int b, juce::MidiBuffer&, juce::Random& rng)
                              {
                                  set (p, "sharp", rng.nextFloat()); set (p, "loFreq", 40.f + 300.f * rng.nextFloat());
                                  set (p, "hiFreq", 4000.f + 10000.f * rng.nextFloat());
                                  if (b % 50 == 0) set (p, "bands", (float) ((b / 50) % 7));
                              }));
        r.push_back (scenario ("changements de preset", 400, [] (VckProcessor& p, int b, juce::MidiBuffer&, juce::Random&)
                              {
                                  if (b % 20 == 0) { auto n = p.presets.getFactoryNames(); p.presets.load (n[(b / 20) % n.size()]); }
                              }));
        r.push_back (scenario ("bypass de l'hote", 200, [] (VckProcessor&, int, juce::MidiBuffer&, juce::Random&) {}, true));
        return r;
    }
}
