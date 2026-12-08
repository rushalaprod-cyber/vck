#include <cstdlib>
// Rendu de reference de vck : chaque preset d'usine joue sur la voix de synthese des tests,
// ecrit en WAV 32 bits flottants. Sert a comparer deux versions (ex. 1.2.0 et 1.2.1) :
//   vckRender <dossier>        puis   python3 Tests/compare_ref.py <dossier A> <dossier B>
// Compile contre n'importe quelle version des sources (API publique du processeur seulement).
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#include <cstdio>

using namespace juce;

namespace
{
struct Voice
{
    double fs; double t = 0; float phase = 0; Random rng { 3 };
    std::array<vck::Svf, 3> f;
    explicit Voice (double sr) : fs (sr) {}
    float next()
    {
        const double sec = t / fs; t += 1;
        const int syl = (int) (sec / 0.32);
        const float within = (float) std::fmod (sec, 0.32) / 0.32f;
        static const float vowels[5][3] = { { 800, 1150, 2900 }, { 400, 2000, 2600 }, { 300, 2300, 3000 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
        const auto& v = vowels[syl % 5];
        for (int k = 0; k < 3; ++k) f[(size_t) k].set (v[k], 9.f, (float) fs);
        const float f0 = 140.f * std::exp2 (((syl * 7) % 12) / 12.f * 0.5f) * (1.f + 0.01f * std::sin ((float) sec * 33.f));
        phase += f0 / (float) fs;
        float src = 0.f;
        if (phase >= 1.f) { phase -= 1.f; src = 1.f; }
        const bool consonant = (syl % 3 == 2) && within < 0.25f;
        float y = 0.f;
        if (! consonant) for (auto& ff : f) y += ff.bp (src * 0.8f);
        else y = rng.nextFloat() * 0.25f - 0.125f;
        if (within > 0.9f) y *= 0.02f;
        return y * 0.9f;
    }
};
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::printf ("usage : vckRender <dossier>\n"); return 1; }
    File dir (File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    dir.createDirectory();
    const double fs = 48000.0;
    const int block = 256, total = (int) (fs * 6.0);
    VckProcessor probe;
    auto names = probe.presets.getFactoryNames();
    for (int i = 0; i < names.size(); ++i)
    {
        VckProcessor p;
        p.setPlayConfigDetails (2, 2, fs, block);
        p.prepareToPlay (fs, block);
        p.presets.load (names[i]);
        // options de comparaison : VCK_NL=<id> VCK_NLV=<valeur> fixe un parametre apres le preset ;
        // VCK_NOTEPOS=1 joue les notes MIDI a 1 s au lieu de 0 (hors de toute transition de depart)
        if (std::getenv ("VCK_NL") != nullptr)
            if (auto* prm = p.apvts.getParameter (std::getenv ("VCK_NL"))) prm->setValueNotifyingHost (std::atof (std::getenv ("VCK_NLV")));
        const bool midi = (int) p.apvts.getRawParameterValue ("source")->load() == 0;
        AudioBuffer<float> out (2, total), buf (4, block);
        Voice v (fs);
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = std::min (block, total - pos);
            buf.clear();
            for (int k = 0; k < n; ++k) { const float x = v.next(); buf.setSample (0, k, x); buf.setSample (1, k, x); }
            MidiBuffer mb;
            if (midi && pos == (std::getenv ("VCK_NOTEPOS") ? (int) (fs * 1.0) / block * block : 0)) for (int nt : { 48, 55, 60, 64 }) mb.addEvent (MidiMessage::noteOn (1, nt, 0.9f), 0);
            AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, n);
            p.processBlock (view, mb);
            out.copyFrom (0, pos, buf, 0, 0, n);
            out.copyFrom (1, pos, buf, 1, 0, n);
        }
        auto f = dir.getChildFile (String (i).paddedLeft ('0', 2) + ".wav");
        f.deleteFile();
        if (auto os = f.createOutputStream())
        {
            WavAudioFormat wav;
            std::unique_ptr<OutputStream> stream (os.release());
            if (auto* w = wav.createWriterFor (stream.get(), fs, 2, 32, {}, 0))
            {
                stream.release();
                std::unique_ptr<AudioFormatWriter> writer (w);
                writer->writeFromAudioSampleBuffer (out, 0, total);
            }
        }
        std::printf ("%02d %s\n", i, names[i].toRawUTF8());
    }
    return 0;
}
