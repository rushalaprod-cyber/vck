// Test hors DAW de vck :
//  - rendu de tous les presets sur une voix de synthese (pas de NaN, pas d'ecretage, pas de silence)
//  - lecteur de clip MIDI : notes au bon echantillon quel que soit le BPM
//  - mode AUTO : la note du robot suit la hauteur de la voix
//  - performance (facteur temps reel) et capture de l'interface (dist/apercu-interface.png)
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>
#include <thread>
#define VCK_ALLOC_HOOK
#include "RtChecks.h"

using namespace juce;

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { std::printf ("  ECHEC : %s\n", msg); ++failures; } } while (0)

// Voix de synthese : impulsions glottiques -> formants de voyelles, + consonnes "s"
static bool gWhisper = false;

struct FakeVoice
{
    double fs; double t = 0; float phase = 0; Random rng { 3 };
    std::array<vck::Svf, 3> f;
    float f0Base = 140.f;
    explicit FakeVoice (double sr) : fs (sr) {}
    float next()
    {
        const double sec = t / fs; t += 1;
        const int syl = (int) (sec / 0.32);
        const float within = (float) std::fmod (sec, 0.32) / 0.32f;
        static const float vowels[5][3] = { { 800, 1150, 2900 }, { 400, 2000, 2600 }, { 300, 2300, 3000 }, { 450, 800, 2830 }, { 325, 700, 2530 } };
        const auto& v = vowels[syl % 5];
        for (int k = 0; k < 3; ++k) f[(size_t) k].set (v[k], 9.f, (float) fs);
        const float f0 = f0Base * std::exp2 (((syl * 7) % 12) / 12.f * 0.5f) * (1.f + 0.01f * std::sin ((float) sec * 33.f));
        phase += f0 / (float) fs;
        float src = 0.f;
        if (phase >= 1.f) { phase -= 1.f; src = 1.f; }
        const bool consonant = (syl % 3 == 2) && within < 0.25f;
        const bool silence = within > 0.9f;
        float y = 0.f;
        if (! consonant) { const float e = gWhisper ? (rng.nextFloat() - 0.5f) * 0.35f : src * 0.8f; for (auto& ff : f) y += ff.bp (e); }
        else y = rng.nextFloat() * 0.25f - 0.125f;
        if (silence) y *= 0.02f;
        return y * 0.9f;
    }
};

struct FakePlayHead : AudioPlayHead
{
    double bpm = 120, ppq = 0; bool playing = true;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing);
        return p;
    }
};

static void setP (VckProcessor& p, const char* id, float v)
{
    if (auto* prm = dynamic_cast<RangedAudioParameter*> (p.apvts.getParameter (id)))
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static void writeWav (const File& f, const AudioBuffer<float>& b, double fs)
{
    f.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> os (f.createOutputStream().release());
    if (os == nullptr) return;
    if (auto w = wav.createWriterFor (os.get(), fs, (unsigned) b.getNumChannels(), 24, {}, 0))
    {
        os.release();
        std::unique_ptr<AudioFormatWriter> writer (w);
        writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

// Rendu complet : voix + accord MIDI tenu (source MIDI) ou rien (AUTO)
static AudioBuffer<float> render (VckProcessor& p, double fs, double seconds, bool holdChord, FakePlayHead* ph = nullptr)
{
    const int block = 480, total = (int) (fs * seconds);
    AudioBuffer<float> out (2, total);
    FakeVoice voice (fs);
    AudioBuffer<float> buf (4, block);
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        buf.clear();
        for (int i = 0; i < n; ++i) { const float v = voice.next(); buf.setSample (0, i, v); buf.setSample (1, i, v); }
        MidiBuffer midi;
        if (holdChord && pos == 0) for (int nt : { 48, 55, 60, 64 }) midi.addEvent (MidiMessage::noteOn (1, nt, 0.9f), 0);
        AudioBuffer<float> view (buf.getArrayOfWritePointers(), p.getTotalNumInputChannels(), n);
        p.processBlock (view, midi);
        if (ph != nullptr) ph->ppq += n / fs * ph->bpm / 60.0;
        out.copyFrom (0, pos, buf, 0, 0, n);
        out.copyFrom (1, pos, buf, 1, 0, n);
    }
    // compense la latence annoncee (mode HQ) pour comparer a la voix d'origine
    const int lat = p.getLatencySamples();
    if (lat > 0 && lat < total)
        for (int c = 0; c < 2; ++c)
        {
            auto* d = out.getWritePointer (c);
            std::memmove (d, d + lat, sizeof (float) * (size_t) (total - lat));
            std::fill (d + total - lat, d + total, 0.f);
        }
    return out;
}

// Intelligibilite : correlation moyenne (par trame) entre la forme spectrale de la voix
// et celle du robot, sur 18 bandes en tiers d'octave environ (300 Hz - 8 kHz)
static float formantMatch (const AudioBuffer<float>& out, double fs)
{
    const int order = 11, N = 1 << order;
    dsp::FFT fft (order);
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.f * vck::pi * (float) i / (float) N);
    FakeVoice v (fs);
    std::vector<float> voice ((size_t) out.getNumSamples());
    for (auto& x : voice) x = v.next();
    auto bandsOf = [&] (const float* x, std::array<float, 12>& b)
    {
        std::vector<float> buf ((size_t) N * 2, 0.f);
        for (int i = 0; i < N; ++i) buf[(size_t) i] = x[i] * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int k = 0; k < 12; ++k)
        {
            // bandes d'une demi-octave : on compare l'enveloppe (les formants), pas les harmoniques
            const double f0 = 250.0 * std::pow (2.0, k * 0.4167), f1 = 250.0 * std::pow (2.0, (k + 1) * 0.4167);
            double e = 1e-12;
            for (int bin = (int) (f0 / fs * N); bin <= (int) (f1 / fs * N); ++bin) e += (double) buf[(size_t) bin] * buf[(size_t) bin];
            b[(size_t) k] = (float) (10.0 * std::log10 (e));
        }
    };
    // enveloppe moyennee sur le coeur de chaque voyelle (les fluctuations aleatoires d'une
    // trame isolee - bruit, battements d'harmoniques - ne disent rien de la qualite)
    const double syl = 0.32;
    const int nSyl = (int) (out.getNumSamples() / fs / syl);
    std::vector<std::array<double, 12>> pa ((size_t) nSyl), pb ((size_t) nSyl);
    for (int pos = (int) fs; pos + N < out.getNumSamples(); pos += N / 4)
    {
        const double c = (pos + N / 2) / fs;
        const int s = (int) (c / syl);
        const double within = std::fmod (c, syl) / syl;
        if (s >= nSyl || within < 0.35 || within > 0.8) continue;
        std::array<float, 12> a {}, b {};
        bandsOf (voice.data() + pos, a);
        bandsOf (out.getReadPointer (0) + pos, b);
        for (int k = 0; k < 12; ++k)
        {
            pa[(size_t) s][(size_t) k] += std::pow (10.0, a[(size_t) k] / 10.0);
            pb[(size_t) s][(size_t) k] += std::pow (10.0, b[(size_t) k] / 10.0);
        }
    }
    double sum = 0; int count = 0;
    for (int s = 0; s < nSyl; ++s)
    {
        if (pa[(size_t) s][0] <= 0.0) continue;
        std::array<double, 12> a {}, b {};
        double ma = 0, mb = 0;
        for (int k = 0; k < 12; ++k)
        {
            a[(size_t) k] = 10.0 * std::log10 (pa[(size_t) s][(size_t) k] + 1e-12); ma += a[(size_t) k];
            b[(size_t) k] = 10.0 * std::log10 (pb[(size_t) s][(size_t) k] + 1e-12); mb += b[(size_t) k];
        }
        ma /= 12; mb /= 12;
        double sab = 0, saa = 0, sbb = 0;
        for (int k = 0; k < 12; ++k)
        {
            const double da = a[(size_t) k] - ma, db = b[(size_t) k] - mb;
            sab += da * db; saa += da * da; sbb += db * db;
        }
        if (saa > 0 && sbb > 0) { sum += sab / std::sqrt (saa * sbb); ++count; }
        if (std::getenv ("VCK_VERBOSE") != nullptr && s < 8)
        {
            std::printf ("    syl %d : ", s);
            for (int k = 0; k < 12; ++k) std::printf ("%4.0f/%-4.0f", a[(size_t) k] - ma, b[(size_t) k] - mb);
            std::printf ("\n");
        }
    }
    return count > 0 ? (float) (sum / count) : 0.f;
}

// 1.2.1 : le lecteur de clip sort des evenements courts (POD) au lieu d'un MidiBuffer
static bool isOn (const vck::ShortMidi& m)  { return (m.status & 0xF0) == 0x90 && m.d2 > 0; }
static bool isOff (const vck::ShortMidi& m) { return (m.status & 0xF0) == 0x80 || ((m.status & 0xF0) == 0x90 && m.d2 == 0); }

static bool finiteAll (const AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    const double fs = 48000.0;
    auto outDir = File::getCurrentWorkingDirectory().getChildFile ("test-output");
    outDir.createDirectory();

    // ------------------------------------------------------------------ presets
    std::vector<String> presetNames;
    { VckProcessor tmp; for (auto& f : tmp.presets.getFactory()) presetNames.push_back (f.name); }
    std::printf ("== Presets (%d)\n", (int) presetNames.size());
    {
        for (int i = 0; i < (int) presetNames.size(); ++i)
        {
            VckProcessor p;
            p.enableAllBuses();
            p.setPlayConfigDetails (2, 2, fs, 480);
            p.prepareToPlay (fs, 480);
            p.presets.load (presetNames[(size_t) i]);
            const int src = (int) p.apvts.getRawParameterValue ("source")->load();
            p.prepareToPlay (fs, 480);
            auto out = render (p, fs, 4.0, src == 0);
            const float peak = out.getMagnitude (0, out.getNumSamples());
            const float rms = out.getRMSLevel (0, (int) fs, out.getNumSamples() - (int) fs);
            const float match = formantMatch (out, fs);
            std::printf ("  %-28s src=%d  crete %5.2f dB  rms %6.1f dB  intelligibilite %.2f\n", presetNames[(size_t) i].toRawUTF8(), src,
                         vck::gainToDb (peak), vck::gainToDb (rms), match);
            CHECK (finiteAll (out), "NaN");
            CHECK (peak <= 1.0001f, "ecretage");
            CHECK (rms > vck::dbToGain (-40.f), "sortie trop faible / silencieuse");
            CHECK (rms < vck::dbToGain (-3.f), "sortie trop forte");
            const String nm (presetNames[(size_t) i]);
            if (i < 9 || nm.contains ("Doubleur 4") || nm.contains ("Woods") || nm.contains ("Hide"))
                writeWav (outDir.getChildFile (File::createLegalFileName (nm) + ".wav"), out, fs);
        }
    }

    // ------------------------------------------------------------------ vocoder seul (sans effets)
    std::printf ("== Intelligibilite du vocoder seul\n");
    {
        struct V { const char* name; std::vector<std::pair<const char*, float>> prm; bool chord; };
        const std::vector<V> variants =
        {
            { "MIDI saw 24b",              { { "source", 0 } }, true },
            { "MIDI saw 24b bright0 sib0", { { "source", 0 }, { "bright", 0 }, { "sibil", 0 } }, true },
            { "MIDI saw 48b",              { { "source", 0 }, { "bands", 5 } }, true },
            { "MIDI noise 48b",            { { "source", 0 }, { "bands", 5 }, { "wave", 5 } }, true },
            { "AUTO saw 24b",              { { "source", 1 } }, false },
            { "AUTO saw 64b sharp1",       { { "source", 1 }, { "bands", 6 }, { "sharp", 1 } }, false },
        };
        for (auto& v : variants)
        {
            VckProcessor p;
            p.setPlayConfigDetails (2, 2, fs, 480);
            p.prepareToPlay (fs, 480);
            setP (p, "reverb", 0);
            for (auto& kv : v.prm) setP (p, kv.first, kv.second);
            p.prepareToPlay (fs, 480);
            auto out = render (p, fs, 4.0, v.chord);
            const float m = formantMatch (out, fs);
            gWhisper = true;
            p.prepareToPlay (fs, 480);
            auto outW = render (p, fs, 4.0, v.chord);
            const float mw = formantMatch (outW, fs);
            gWhisper = false;
            std::printf ("  %-28s intelligibilite %.2f   (voix chuchotee : %.2f)\n", v.name, m, mw);
            // voix chuchotee = enveloppe de formants pure : le robot doit la suivre de pres
            if (v.chord) CHECK (mw > 0.8f, "le robot ne suit pas les formants");
            CHECK (m > 0.65f, "intelligibilite (voix chantee)");
        }
    }

    // ------------------------------------------------------------------ AUTO : suivi de la voix
    std::printf ("== AUTO (suivi de hauteur)\n");
    {
        vck::PitchTracker t; t.prepare (fs);
        for (float f0 : { 82.f, 110.f, 196.f, 330.f, 523.f })
        {
            float ph = 0.f, est = 0.f;
            for (int i = 0; i < (int) fs / 2; ++i)
            {
                ph += f0 / (float) fs; if (ph >= 1.f) ph -= 1.f;
                const float x = 0.3f * (std::sin (2.f * vck::pi * ph) + 0.5f * std::sin (4.f * vck::pi * ph) + 0.3f * std::sin (6.f * vck::pi * ph));
                if (t.push (x) && t.voiced) est = t.freq;
            }
            const float err = 1200.f * std::abs (std::log2 (est / f0));
            std::printf ("  %6.1f Hz -> %6.1f Hz (%4.1f cents)\n", f0, est, err);
            CHECK (err < 15.f, "hauteur mal detectee");
        }
        CHECK (vck::scales::quantize (61.4f, 0, 2) == 62.f, "quantification majeur");
        CHECK (vck::scales::quantize (63.2f, 9, 3) == 62.f || vck::scales::quantize (63.2f, 9, 3) == 64.f, "quantification mineur");
        CHECK (vck::scales::degreeUp (60.f, 2, 0, 2) == 64.f, "tierce majeure");
        CHECK (vck::scales::degreeUp (60.f, 4, 0, 2) == 67.f, "quinte");
    }

    // ------------------------------------------------------------------ clip MIDI + BPM
    std::printf ("== Clip MIDI (BPM)\n");
    {
        // fichier .mid de 2 mesures : 8 noires
        MidiMessageSequence seq;
        for (int k = 0; k < 8; ++k)
        {
            seq.addEvent (MidiMessage::noteOn (1, 60 + k, 0.8f), k * 480.0);
            seq.addEvent (MidiMessage::noteOff (1, 60 + k), k * 480.0 + 400.0);
        }
        seq.updateMatchedPairs();
        MidiFile mf; mf.setTicksPerQuarterNote (480); mf.addTrack (seq);
        auto midFile = outDir.getChildFile ("test.mid");
        midFile.deleteFile();
        { FileOutputStream os (midFile); mf.writeTo (os); }

        vck::Clip clip; String err;
        CHECK (vck::Clip::load (midFile, clip, err), "lecture du .mid");
        CHECK ((int) clip.notes.size() == 8, "nombre de notes");
        CHECK (std::abs (clip.lengthBeats - 8.0) < 1e-6, "longueur 2 mesures");

        for (double bpm : { 90.0, 128.0, 174.0 })
        {
            static vck::ClipPlayer pl; pl.reset();
            const double bps = bpm / 60.0 / fs;
            std::vector<int> onsets;
            double beat = 0; long long sample = 0;
            const int blocks = (int) std::ceil (20.0 * 60.0 / bpm * fs / 480.0);   // 20 temps = 2,5 tours de clip
            for (int b = 0; b < blocks; ++b)
            {
                vck::ClipPlayer::Out mb;
                pl.process (clip, beat, bps, 480, 0, true, mb);
                for (const auto& m : mb) if (isOn (m)) onsets.push_back ((int) (sample + m.pos));
                beat += 480 * bps; sample += 480;
            }
            const double spb = 60.0 / bpm * fs;
            int worst = 0;
            for (size_t k = 0; k < onsets.size() && k < 16; ++k)
                worst = std::max (worst, std::abs (onsets[k] - (int) std::llround ((double) k * spb)));
            std::printf ("  %5.1f BPM : %d notes jouees, ecart max %d echantillon(s)\n", bpm, (int) onsets.size(), worst);
            CHECK (onsets.size() >= 16, "boucle du clip");
            CHECK (worst <= 1, "precision des notes");
        }

        // dans le plugin, avec un DAW simule
        VckProcessor p;
        p.setPlayConfigDetails (2, 2, fs, 480);
        p.prepareToPlay (fs, 480);
        FakePlayHead ph; ph.bpm = 100;
        p.setPlayHead (&ph);
        CHECK (p.loadMidi (midFile, err), "chargement dans le plugin");
        setP (p, "source", 0);
        auto out = render (p, fs, 5.0, false, &ph);
        const float rms = out.getRMSLevel (0, 0, out.getNumSamples());
        std::printf ("  plugin + DAW 100 BPM : rms %.1f dB\n", vck::gainToDb (rms));
        CHECK (rms > vck::dbToGain (-40.f), "le clip ne joue pas");
        writeWav (outDir.getChildFile ("clip-midi-100bpm.wav"), out, fs);

        // etat : le clip est sauve avec le projet
        MemoryBlock mb; p.getStateInformation (mb);
        VckProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (q.getClipCopy().notes.size() == 8, "clip restaure depuis l'etat");
        p.setPlayHead (nullptr);
    }

    // ------------------------------------------------------------------ performance
    std::printf ("== Performance\n");
    {
        VckProcessor p;
        p.setPlayConfigDetails (2, 2, fs, 480);
        p.prepareToPlay (fs, 480);
        setP (p, "source", 0); setP (p, "bands", 6); setP (p, "wave", 3); setP (p, "unison", 7);
        setP (p, "dblVoices", 2); setP (p, "ensemble", 0.5f); setP (p, "delayMix", 0.3f); setP (p, "reverb", 0.4f);
        const auto t0 = Time::getMillisecondCounterHiRes();
        render (p, fs, 10.0, true);
        const double ms = Time::getMillisecondCounterHiRes() - t0;
        std::printf ("  64 bandes, 4 notes x 7 osc, doubleur 4 voix, effets : 10 s en %.0f ms (x%.0f temps reel)\n", ms, 10000.0 / ms);
        CHECK (ms < 4000.0, "trop lent");
    }

    // ------------------------------------------------------------------ claquements
    // "indice de clic" : plus grande derivee seconde, rapportee au niveau local du signal.
    // Un son continu (voix, synthe) reste bas ; une discontinuite (clic) le fait exploser.
    std::printf ("== Claquements\n");
    auto clickScore = [&] (const AudioBuffer<float>& b)
    {
        const float* x = b.getReadPointer (0);
        const int N = b.getNumSamples(), win = (int) (0.02 * fs);
        double e = 0; std::vector<float> rms ((size_t) N, 0.f);
        for (int i = 0; i < N; ++i)
        {
            e += (double) x[i] * x[i];
            if (i >= win) e -= (double) x[i - win] * x[i - win];
            rms[(size_t) i] = (float) std::sqrt (std::max (0.0, e) / win);
        }
        float worst = 0.f;
        for (int i = 2 + win; i < N - 1; ++i)
        {
            const float d2 = std::abs (x[i] - 2.f * x[i - 1] + x[i - 2]);
            worst = std::max (worst, d2 / (rms[(size_t) std::max (0, i - win / 2)] + 0.003f));
        }
        return worst;
    };
    {
        // reference : un preset tenu sans rien toucher
        VckProcessor ref; ref.setPlayConfigDetails (2, 2, fs, 480); ref.prepareToPlay (fs, 480);
        ref.presets.load ("Init");
        const float base = clickScore (render (ref, fs, 4.0, false));

        // changement de preset toutes les 0,3 s pendant que la voix chante
        VckProcessor p; p.setPlayConfigDetails (2, 2, fs, 480); p.prepareToPlay (fs, 480);
        const int block = 480, total = (int) (fs * 6.0);
        AudioBuffer<float> out (2, total), buf (2, block);
        FakeVoice voice (fs);
        int k = 0;
        for (int pos = 0; pos < total; pos += block)
        {
            if (pos % (int) (0.3 * fs) < block) p.presets.load (presetNames[(size_t) (k++ % (int) presetNames.size())]);
            buf.clear();
            for (int i = 0; i < block; ++i) { const float v = voice.next(); buf.setSample (0, i, v); buf.setSample (1, i, v); }
            MidiBuffer mb;
            p.processBlock (buf, mb);
            out.copyFrom (0, pos, buf, 0, 0, block); out.copyFrom (1, pos, buf, 1, 0, block);
        }
        const float sw = clickScore (out);
        writeWav (outDir.getChildFile ("changements-de-presets.wav"), out, fs);
        std::printf ("  indice de clic : preset tenu %.2f   changements de preset %.2f\n", base, sw);
        CHECK (sw < base * 2.5f + 0.5f, "clic au changement de preset");

        // nombre de bandes change en continu (le pire cas pour un vocoder)
        VckProcessor q; q.setPlayConfigDetails (2, 2, fs, 480); q.prepareToPlay (fs, 480);
        AudioBuffer<float> out2 (2, total);
        FakeVoice voice2 (fs);
        for (int pos = 0, j = 0; pos < total; pos += block, ++j)
        {
            if (j % 20 == 0) setP (q, "bands", (float) ((j / 20) % 7));
            setP (q, "sharp", 0.5f + 0.5f * std::sin ((float) j * 0.05f));
            buf.clear();
            for (int i = 0; i < block; ++i) { const float v = voice2.next(); buf.setSample (0, i, v); buf.setSample (1, i, v); }
            MidiBuffer mb;
            q.processBlock (buf, mb);
            out2.copyFrom (0, pos, buf, 0, 0, block);
        }
        const float sb = clickScore (out2);
        std::printf ("  indice de clic : bandes / finesse modifiees en continu %.2f\n", sb);
        CHECK (sb < base * 2.5f + 0.5f, "clic au changement de bandes");
    }

    // ------------------------------------------------------------------ MIDI sans notes -> AUTO
    std::printf ("== Source MIDI sans notes\n");
    {
        VckProcessor p; p.setPlayConfigDetails (2, 2, fs, 480); p.prepareToPlay (fs, 480);
        p.presets.load ("Around The World");
        CHECK ((int) p.apvts.getRawParameterValue ("source")->load() == 0, "preset MIDI");
        auto out = render (p, fs, 4.0, false);
        const float rms = out.getRMSLevel (0, (int) fs, out.getNumSamples() - (int) fs);
        std::printf ("  preset MIDI sans aucune note : rms %.1f dB (bascule AUTO %s)\n", vck::gainToDb (rms), p.uiAutoActive.load() ? "oui" : "non");
        CHECK (rms > vck::dbToGain (-40.f), "preset MIDI muet sans notes");
        auto out2 = render (p, fs, 2.0, true);
        CHECK (! p.uiAutoActive.load(), "le MIDI ne reprend pas la main");
    }

    // ------------------------------------------------------------------ gamme, undo, latence
    std::printf ("== Gamme / undo / latence\n");
    {
        VckProcessor p; p.setPlayConfigDetails (2, 2, fs, 480); p.prepareToPlay (fs, 480);
        setP (p, "key", 9); setP (p, "scale", 3);
        p.undo.beginNewTransaction();
        p.presets.load ("One More Time");
        p.presets.load ("Woods");
        CHECK ((int) p.apvts.getRawParameterValue ("key")->load() == 9, "le preset a change la tonalite");
        CHECK ((int) p.apvts.getRawParameterValue ("scale")->load() == 3, "le preset a change la gamme");
        const float h = p.apvts.getRawParameterValue ("harmony")->load();
        p.undo.undo();
        CHECK (p.apvts.getRawParameterValue ("harmony")->load() != h || h == 0.f, "undo du preset");
        p.resetAllParameters();
        CHECK ((int) p.apvts.getRawParameterValue ("key")->load() == 9, "reset garde la gamme");
        CHECK (std::abs (p.apvts.getRawParameterValue ("formant")->load()) < 1e-4f, "reset");
        p.undo.undo();
        std::printf ("  presets : tonalite et gamme conservees, undo / reset OK\n");

        render (p, fs, 0.2, false);
        const int hq = p.getLatencySamples();
        setP (p, "noLatency", 1);
        render (p, fs, 0.2, false);
        p.reportLatencyIfChanged();   // 1.2.1 : l'hote est prevenu depuis le thread message (minuterie)
        const int nl = p.getLatencySamples();
        std::printf ("  latence HQ %d echantillons (%.1f ms), NO LATENCY %d\n", hq, 1000.0 * hq / fs, nl);
        CHECK (hq > 0 && nl == 0, "NO LATENCY");
    }

    // ------------------------------------------------------------------ doubleur : precision du desaccord
    std::printf ("== Doubleur\n");
    {
        // sinus 220 Hz -> une seule voix doublee a +20 cents : la frequence mesuree doit etre 222.56 Hz
        vck::Doubler d; d.prepare (fs);
        vck::DoublerParams dp; dp.voices = 1; dp.mix = 1.f; dp.direct = 0.f; dp.drift = 0.f; dp.hpf = 20.f; dp.lpf = 20000.f;
        dp.v[0] = { 12.f, 20.f, 0.f, 0.f }; dp.v[1] = { 12.f, 20.f, 0.f, -100.f };
        d.setParams (dp);
        const int N = (int) fs * 3;
        std::vector<float> y ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            float L = 0.5f * std::sin (2.f * vck::pi * 220.f * (float) i / (float) fs), R = L;
            d.process (L, R);
            y[(size_t) i] = L + R;
        }
        // frequence par passages a zero sur les 2 dernieres secondes
        int zc = 0; double first = -1, last = -1;
        for (int i = (int) fs + 1; i < N; ++i)
            if (y[(size_t) i - 1] < 0.f && y[(size_t) i] >= 0.f)
            {
                const double t = (i - 1) + y[(size_t) i - 1] / (y[(size_t) i - 1] - y[(size_t) i]);
                if (first < 0) first = t; last = t; ++zc;
            }
        const double f = (zc - 1) / ((last - first) / fs);
        const double cents = 1200.0 * std::log2 (f / 220.0);
        // regularite de l'enveloppe (pas de "flanger" / peigne) : ecart-type du niveau
        double mn = 1e9, mx = 0;
        for (int b = 1; b < 30; ++b)
        {
            double e = 0; const int s0 = (int) fs + b * 3200;
            for (int i = 0; i < 1600; ++i) e += (double) y[(size_t) (s0 + i)] * y[(size_t) (s0 + i)];
            mn = std::min (mn, e); mx = std::max (mx, e);
        }
        const double ripple = 10.0 * std::log10 (mx / std::max (1e-12, mn));
        std::printf ("  +20 cents demandes : %.2f cents mesures, ondulation du niveau %.2f dB\n", cents, ripple);
        CHECK (std::abs (cents - 20.0) < 1.5, "desaccord imprecis");
        CHECK (ripple < 1.5, "doubleur : niveau instable (peigne)");
    }

    // ------------------------------------------------------------------ clip : gate, longueur, export, undo
    std::printf ("== Clip : gate / longueur / export / undo\n");
    {
        vck::Clip c; c.name = "suite"; c.lengthBeats = 8.0;
        for (int k = 0; k < 4; ++k) c.notes.push_back ({ (double) k * 2.0, 1.0, 60 + k * 2, 0.9f, false });
        // GATE 50 % : chaque note dure une croche au lieu d'une noire
        static vck::ClipPlayer pl; pl.reset();
        const double bps = 120.0 / 60.0 / fs;
        int onAt = -1, offAt = -1; long long smp = 0; double beat = 0;
        for (int b = 0; b < 200 && offAt < 0; ++b)
        {
            vck::ClipPlayer::Out mb;
            pl.process (c, beat, bps, 480, 0, true, mb, 0.5);
            for (const auto& m : mb)
            {
                if (isOn (m) && onAt < 0) onAt = (int) (smp + m.pos);
                if (isOff (m) && onAt >= 0 && offAt < 0) offAt = (int) (smp + m.pos);
            }
            beat += 480 * bps; smp += 480;
        }
        const double lenBeats = (offAt - onAt) * bps;
        std::printf ("  GATE 50 %% : note jouee %.3f temps (ecrite 1.000)\n", lenBeats);
        CHECK (std::abs (lenBeats - 0.5) < 0.01, "gate");

        // boucle de 8 temps : la 1re note revient au temps 8
        pl.reset(); beat = 0; smp = 0;
        std::vector<long long> ons;
        for (int b = 0; b < 1000; ++b)
        {
            vck::ClipPlayer::Out mb;
            pl.process (c, beat, bps, 480, 0, true, mb);
            for (const auto& m : mb) if (isOn (m) && m.d1 == 60) ons.push_back (smp + m.pos);
            beat += 480 * bps; smp += 480;
        }
        CHECK (ons.size() >= 2 && std::llabs ((ons[1] - ons[0]) - (long long) std::llround (8.0 / bps)) <= 1, "longueur de boucle");

        // export .mid puis relecture
        auto mid = outDir.getChildFile ("export.mid");
        CHECK (c.save (mid, 97.0), "export .mid");
        vck::Clip back; String err;
        CHECK (vck::Clip::load (mid, back, err) && back.notes.size() == 4 && std::abs (back.notes[2].start - 4.0) < 0.01, "relecture du .mid exporte");

        // undo / redo du clip dans le plugin
        VckProcessor p;
        p.pushClipUndo(); p.setClip (c);
        auto c2 = c; c2.notes.pop_back(); p.pushClipUndo(); p.setClip (c2);
        CHECK (p.getClipCopy().notes.size() == 3, "edition");
        CHECK (p.clipUndo() && p.getClipCopy().notes.size() == 4, "undo du clip");
        CHECK (p.clipRedo() && p.getClipCopy().notes.size() == 3, "redo du clip");
        std::printf ("  boucle, export / relecture .mid, undo / redo du clip : OK\n");
    }

    // ------------------------------------------------------------------ harmonies en stereo
    std::printf ("== Largeur des harmonies\n");
    {
        auto side = [&] (float w)
        {
            VckProcessor p; p.setPlayConfigDetails (2, 2, fs, 480); p.prepareToPlay (fs, 480);
            setP (p, "source", 1); setP (p, "harmony", 3); setP (p, "harmWidth", w); setP (p, "reverb", 0);
            auto out = render (p, fs, 3.0, false);
            double s2 = 0, m2 = 0;
            for (int i = (int) fs; i < out.getNumSamples(); ++i)
            {
                const double l = out.getSample (0, i), r = out.getSample (1, i);
                s2 += (l - r) * (l - r); m2 += (l + r) * (l + r);
            }
            return 10.0 * std::log10 ((s2 + 1e-12) / (m2 + 1e-12));
        };
        const double w0 = side (0.f), w1 = side (1.f);
        std::printf ("  rapport cote / centre : largeur 0 %% = %.1f dB, 100 %% = %.1f dB\n", w0, w1);
        CHECK (w1 > w0 + 10.0, "largeur des harmonies");
    }


    // ================================================================== 1.2.1 : temps reel et robustesse
    std::printf ("== 1.2.1 : allocations sur le thread audio (audit P0 n° 1 a 4)\n");
    {
        for (auto& r : rt::runAll())
        {
            std::printf ("  %-34s allocations %ld   liberations %ld\n", r.name, r.allocs, r.frees);
            CHECK (r.allocs == 0 && r.frees == 0, (String ("allocation sur le thread audio : ") + r.name).toRawUTF8());
        }
    }

    std::printf ("== 1.2.1 : pire bloc (audit P0 n° 5 a 7)\n");
    {
        // banc complet en une fois (ce que 1.2.0 faisait dans un seul bloc a chaque mouvement)
        {
            static vck::Bank bank;
            const double t0 = Time::getMillisecondCounterHiRes();
            for (int k = 0; k < 20; ++k) bank.design (64, 60.f + (float) k, 12000.f, 0.5f, (float) fs, false);
            std::printf ("  conception complete du banc 64 bandes : %.0f us (1.2.0 : dans le bloc, a chaque mouvement de SHARP / LOW / HIGH)\n",
                         (Time::getMillisecondCounterHiRes() - t0) * 1000.0 / 20.0);
        }
        for (int B : { 32, 64, 128, 512 })
        {
            double bestWorst = 1e9, p99 = 0.0;
            for (int trial = 0; trial < 3; ++trial)
            {
                VckProcessor p;
                p.setPlayConfigDetails (2, 2, fs, B);
                p.prepareToPlay (fs, B);
                rt::PlayHead ph; p.setPlayHead (&ph);
                p.setClip (rt::makeClip (64, 8.0));
                setP (p, "source", 0); setP (p, "bands", 6); setP (p, "unison", 7); setP (p, "dblVoices", 2);
                setP (p, "reverb", 0.3f); setP (p, "delayMix", 0.3f); setP (p, "ensemble", 0.5f); setP (p, "phaser", 0.5f); setP (p, "comp", 0.5f);
                AudioBuffer<float> buf (4, B);
                FakeVoice v (fs);
                Random rng (11);
                std::vector<double> times;
                const int blocks = (int) (4.0 * fs / B);
                for (int b = 0; b < blocks; ++b)
                {
                    // automation continue de la forme du banc + bascules NO LATENCY
                    setP (p, "sharp", rng.nextFloat()); setP (p, "loFreq", 40.f + 300.f * rng.nextFloat());
                    setP (p, "hiFreq", 4000.f + 10000.f * rng.nextFloat());
                    if (b % 300 == 150) setP (p, "noLatency", (b / 300) % 2 == 0 ? 1.f : 0.f);
                    for (int i = 0; i < B; ++i) { const float x = v.next(); buf.setSample (0, i, x); buf.setSample (1, i, x); }
                    MidiBuffer mb;
                    if (b % 40 == 0) mb.addEvent (MidiMessage::noteOn (1, 50 + b % 20, 0.8f), 0);
                    AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, B);
                    const double t0 = Time::getMillisecondCounterHiRes();
                    p.processBlock (view, mb);
                    times.push_back (Time::getMillisecondCounterHiRes() - t0);
                    ph.ppq += B / fs * 2.0;
                }
                p.setPlayHead (nullptr);
                std::sort (times.begin(), times.end());
                bestWorst = std::min (bestWorst, times.back());
                p99 = std::max (p99, times[(size_t) (times.size() * 99 / 100)]);
            }
            const double budget = 1000.0 * B / fs;
            std::printf ("  bloc de %3d : pire %.3f ms, 99e centile %.3f ms, budget %.3f ms (pire = %.0f %% du budget)\n",
                         B, bestWorst, p99, budget, 100.0 * bestWorst / budget);
            if (B >= 64) CHECK (bestWorst < budget, "pire bloc plus long que le temps reel");
        }
    }

    std::printf ("== 1.2.1 : bascule NO LATENCY (notes, clic, latence)\n");
    {
        // une note-off en attente dans la file au moment de la bascule ne doit pas etre perdue
        VckProcessor p; p.setPlayConfigDetails (2, 2, fs, 480); p.prepareToPlay (fs, 480);
        setP (p, "source", 0);
        AudioBuffer<float> buf (4, 480);
        auto block = [&] (MidiBuffer& mb) { buf.clear(); AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, 480); p.processBlock (view, mb); };
        { MidiBuffer mb; mb.addEvent (MidiMessage::noteOn (1, 60, 0.9f), 0); block (mb); }
        for (int i = 0; i < 10; ++i) { MidiBuffer mb; block (mb); }
        { MidiBuffer mb; mb.addEvent (MidiMessage::noteOff (1, 60), 470); block (mb); }   // note-off encore dans la file (HQ : +840)
        { MidiBuffer mb; setP (p, "noLatency", 1); block (mb); }
        for (int i = 0; i < 100; ++i) { MidiBuffer mb; block (mb); }
        bool stuck = false; for (auto& w : p.uiInNotes) stuck = stuck || w.load() != 0u;
        bool sounding = false; for (auto& w : p.uiNotes) sounding = sounding || w.load() != 0u;
        std::printf ("  note-off en attente pendant la bascule : %s\n", (stuck || sounding) ? "PERDUE (note bloquee)" : "jouee");
        CHECK (! stuck && ! sounding, "note bloquee apres la bascule NO LATENCY");
        p.reportLatencyIfChanged();
        CHECK (p.getLatencySamples() == 0, "latence NO LATENCY annoncee");
        setP (p, "noLatency", 0);
        { MidiBuffer mb; block (mb); }
        p.reportLatencyIfChanged();
        CHECK (p.getLatencySamples() == 840, "latence HQ annoncee");

        // clic : BYPASS sur un sinus, on bascule ; le plus grand saut entre deux echantillons
        // ne doit pas depasser celui du sinus lui-meme (plus une marge)
        VckProcessor q; q.setPlayConfigDetails (2, 2, fs, 256); q.prepareToPlay (fs, 256);
        setP (q, "bypass", 1);
        AudioBuffer<float> b2 (4, 256);
        double ph = 0.0; float last = 0.f, worstJump = 0.f; bool first = true;
        for (int k = 0; k < 400; ++k)
        {
            if (k == 100 || k == 200 || k == 300) setP (q, "noLatency", k == 200 ? 0.f : 1.f);
            for (int i = 0; i < 256; ++i) { const float x = 0.5f * (float) std::sin (ph); ph += 2.0 * MathConstants<double>::pi * 440.0 / fs; b2.setSample (0, i, x); b2.setSample (1, i, x); }
            MidiBuffer mb; AudioBuffer<float> view (b2.getArrayOfWritePointers(), 2, 256); q.processBlock (view, mb);
            for (int i = 0; i < 256; ++i) { const float y = b2.getSample (0, i); if (! first && k > 20) worstJump = std::max (worstJump, std::abs (y - last)); last = y; first = false; }
        }
        const float sineStep = 0.5f * (float) (2.0 * MathConstants<double>::pi * 440.0 / fs);
        std::printf ("  plus grand saut pendant 3 bascules : %.4f (pente max du sinus %.4f)\n", worstJump, sineStep);
        CHECK (worstJump < sineStep * 1.6f, "clic a la bascule NO LATENCY");
    }

    std::printf ("== 1.2.1 : fin de boucle du clip\n");
    {
        // note qui finit pile en fin de boucle (bug 1.2.0 : jamais de note-off)
        vck::Clip c; c.lengthBeats = 4.0;
        c.notes.push_back ({ 0.0, 1.0, 60, 0.8f, false });
        c.notes.push_back ({ 3.0, 1.0, 67, 0.8f, false });
        static vck::ClipPlayer pl; pl.reset();
        const double bps = 120.0 / 60.0 / fs;
        double beat = 0; int ons67 = 0, offs67 = 0; bool heldAtLoop = false;
        for (int b = 0; b < 300; ++b)
        {
            vck::ClipPlayer::Out mb;
            pl.process (c, beat, bps, 480, 0, true, mb);
            for (const auto& m : mb) if (m.d1 == 67) { if (isOn (m)) ++ons67; else if (isOff (m)) ++offs67; }
            beat += 480 * bps;
            if (beat > 4.05 && beat < 4.3 && ons67 > offs67) heldAtLoop = true;
        }
        std::printf ("  note 3 -> 4 (fin de boucle) : %d note-on, %d note-off%s\n", ons67, offs67, heldAtLoop ? ", TENUE apres la boucle" : "");
        CHECK (! heldAtLoop && ons67 > 0 && std::abs (ons67 - offs67) <= 1, "note-off en fin de boucle");
    }

    std::printf ("== 1.2.1 : edition du clip pendant la lecture (deux threads)\n");
    {
        VckProcessor p; p.setPlayConfigDetails (2, 2, fs, 128); p.prepareToPlay (fs, 128);
        rt::PlayHead ph; p.setPlayHead (&ph);
        setP (p, "source", 0);
        std::atomic<bool> stop { false };
        std::atomic<int> edits { 0 };
        std::thread editor ([&]
        {
            Random r (5);
            while (! stop.load())
            {
                p.setClip (rt::makeClip (1 + r.nextInt (400), 4.0 + 4.0 * r.nextInt (3)));
                if (r.nextInt (10) == 0) p.clearMidi();
                (void) p.getClipCopy();
                ++edits;
                std::this_thread::sleep_for (std::chrono::microseconds (300));
            }
        });
        AudioBuffer<float> buf (4, 128);
        FakeVoice v (fs);
        bool finite = true; int notesSeen = 0;
        const long a0 = rt::allocs.load();
        for (int b = 0; b < 3000; ++b)
        {
            for (int i = 0; i < 128; ++i) { const float x = v.next(); buf.setSample (0, i, x); buf.setSample (1, i, x); }
            MidiBuffer mb; AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, 128);
            { rt::AudioScope sc; p.processBlock (view, mb); }
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 128; ++i) finite = finite && std::isfinite (buf.getSample (c, i));
            for (auto& w : p.uiNotes) if (w.load() != 0u) { ++notesSeen; break; }
            ph.ppq += 128 / fs * 2.0;
        }
        stop = true; editor.join();
        p.setPlayHead (nullptr);
        std::printf ("  %d editions pendant 8 s de lecture : sortie %s, notes jouees %s, allocations audio %ld\n",
                     edits.load(), finite ? "propre" : "NaN", notesSeen > 0 ? "oui" : "non", rt::allocs.load() - a0);
        CHECK (finite && notesSeen > 0 && rt::allocs.load() == a0, "edition concurrente du clip");
    }

    std::printf ("== 1.2.1 : sauvegarde / restauration (parametres, clip, slots A-D, taille)\n");
    {
        VckProcessor p; p.setPlayConfigDetails (2, 2, fs, 480); p.prepareToPlay (fs, 480);
        p.presets.load ("Digital Love");
        setP (p, "formant", 3.5f); setP (p, "key", 4); setP (p, "noLatency", 1);
        p.setClip (rt::makeClip (12, 8.0));
        p.copySlotTo (1);                           // B = copie de A
        p.selectSlot (2); setP (p, "formant", -6.f); // C modifie
        p.selectSlot (0);
        p.editorWidth = 1000;
        MemoryBlock mb; p.getStateInformation (mb);
        VckProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        bool same = true;
        for (auto* prm : p.getParameters())
            if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
                same = same && std::abs (rp->getValue() - q.apvts.getParameter (rp->getParameterID())->getValue()) < 1e-6f;
        CHECK (same, "parametres restaures");
        CHECK (q.getClipCopy().notes.size() == 12 && std::abs (q.getClipCopy().lengthBeats - 8.0) < 1e-9, "clip restaure");
        CHECK (q.slotHasState (1) && q.slotHasState (2) && ! q.slotHasState (3), "slots restaures");
        q.selectSlot (2);
        CHECK (std::abs (q.apvts.getRawParameterValue ("formant")->load() + 6.f) < 1e-3f, "contenu du slot C");
        CHECK (q.editorWidth.load() == 1000, "taille de l'interface restauree");
        CHECK (q.presets.getCurrent() == p.presets.getCurrent(), "nom du preset restaure");
        // ancien etat (1.2.0, sans slots ni taille) : se charge toujours
        auto xml = p.apvts.copyState().createXml();
        MemoryBlock old; AudioProcessor::copyXmlToBinary (*xml, old);
        VckProcessor r; r.setStateInformation (old.getData(), (int) old.getSize());
        CHECK (r.editorWidth.load() == 0 && std::abs (r.apvts.getRawParameterValue ("formant")->load() - 3.5f) < 1e-3f, "etat 1.2.0");
        // etat corrompu : ignore sans plantage
        const char junk[] = "pas un etat";
        r.setStateInformation (junk, (int) sizeof (junk));
        std::printf ("  parametres, clip, slots A-D, taille, etat 1.2.0, etat corrompu : OK\n");
    }

    std::printf ("== 1.2.1 : presets (chargement, etat, suivant / precedent)\n");
    {
        VckProcessor p; p.setPlayConfigDetails (2, 2, fs, 480); p.prepareToPlay (fs, 480);
        const auto names = p.presets.getFactoryNames();
        int ok = 0;
        for (auto& nm : names)
        {
            p.presets.load (nm);
            MemoryBlock mb; p.getStateInformation (mb);
            VckProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
            bool same = q.presets.getCurrent() == nm;
            for (auto* prm : p.getParameters())
                if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
                    same = same && std::abs (rp->getValue() - q.apvts.getParameter (rp->getParameterID())->getValue()) < 1e-6f;
            ok += same ? 1 : 0;
        }
        p.presets.load (names[0]); p.presets.previous();
        const bool wrap = p.presets.getCurrent() != names[0];
        p.presets.next();
        std::printf ("  %d / %d presets identiques apres sauvegarde du projet ; precedent / suivant %s\n", ok, names.size(), (wrap && p.presets.getCurrent() == names[0]) ? "OK" : "KO");
        CHECK (ok == names.size(), "preset different apres restauration");
        CHECK (wrap && p.presets.getCurrent() == names[0], "precedent / suivant");
    }

    std::printf ("== 1.2.1 : cas limites (frequences, tailles de bloc, mono, MIDI en rafale, gros clip)\n");
    {
        bool allFinite = true;
        for (double sr : { 44100.0, 96000.0, 192000.0 })
            for (int B : { 1, 17, 4096 })
            {
                VckProcessor p; p.setPlayConfigDetails (2, 2, sr, B); p.prepareToPlay (sr, B);
                p.presets.load ("Harder Better Faster");
                setP (p, "dblVoices", 2);
                AudioBuffer<float> buf (4, B);
                FakeVoice v (sr);
                const int blocks = (int) (0.5 * sr / B) + 1;
                for (int b = 0; b < blocks; ++b)
                {
                    for (int i = 0; i < B; ++i) { const float x = v.next(); buf.setSample (0, i, x); buf.setSample (1, i, x); }
                    MidiBuffer mb; if (b == 0) mb.addEvent (MidiMessage::noteOn (1, 57, 0.9f), 0);
                    if (b == blocks / 2) setP (p, "noLatency", 1);
                    AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, B); p.processBlock (view, mb);
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < B; ++i) allFinite = allFinite && std::isfinite (buf.getSample (c, i)) && std::abs (buf.getSample (c, i)) <= 1.f;
                }
            }
        CHECK (allFinite, "NaN ou depassement selon la frequence / la taille de bloc");
        // mono
        {
            VckProcessor p;
            AudioProcessor::BusesLayout l; l.inputBuses.add (AudioChannelSet::mono()); l.outputBuses.add (AudioChannelSet::mono()); l.inputBuses.add (AudioChannelSet::disabled());
            const bool okLayout = p.setBusesLayout (l);
            p.prepareToPlay (fs, 256);
            AudioBuffer<float> buf (1, 256); FakeVoice v (fs); bool fin = true;
            for (int b = 0; b < 200; ++b) { for (int i = 0; i < 256; ++i) buf.setSample (0, i, v.next()); MidiBuffer mb; p.processBlock (buf, mb);
                                            for (int i = 0; i < 256; ++i) fin = fin && std::isfinite (buf.getSample (0, i)); }
            CHECK (okLayout && fin, "mono");
        }
        // MIDI en rafale : 20 000 evenements dans un bloc (plus que la file) -> pas de plantage
        {
            VckProcessor p; p.setPlayConfigDetails (2, 2, fs, 512); p.prepareToPlay (fs, 512); setP (p, "source", 0);
            AudioBuffer<float> buf (4, 512); buf.clear();
            MidiBuffer mb; for (int k = 0; k < 10000; ++k) { mb.addEvent (MidiMessage::noteOn (1, k % 128, 0.5f), k % 512); mb.addEvent (MidiMessage::noteOff (1, k % 128), k % 512); }
            AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, 512);
            p.processBlock (view, mb);
            for (int b = 0; b < 50; ++b) { MidiBuffer e; p.processBlock (view, e); }
            CHECK (std::isfinite (buf.getSample (0, 0)), "MIDI en rafale");
        }
        // clip de 5000 notes : limite a 4096 (capacite fixe du lecteur)
        {
            VckProcessor p;
            p.setClip (rt::makeClip (5000, 64.0));
            CHECK ((int) p.getClipCopy().notes.size() == vck::Clip::maxNotes, "clip limite a 4096 notes");
            vck::Clip e; e.lengthBeats = 0.0; p.setClip (e);   // clip vide / longueur nulle
            AudioBuffer<float> buf (4, 256); buf.clear(); p.setPlayConfigDetails (2, 2, fs, 256); p.prepareToPlay (fs, 256);
            setP (p, "source", 0);
            for (int b = 0; b < 20; ++b) { MidiBuffer mb; AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, 256); p.processBlock (view, mb); }
        }
        std::printf ("  44,1 / 96 / 192 kHz x blocs de 1 / 17 / 4096, mono, 20 000 evenements MIDI, clip de 5000 notes : OK\n");
    }

    std::printf ("== 1.2.1 : bypass de l'hote aligne sur la latence\n");
    {
        VckProcessor p; p.setPlayConfigDetails (2, 2, fs, 256); p.prepareToPlay (fs, 256);
        p.presets.load ("Robot Rock");
        const int lat = p.getLatencySamples();
        const int total = 256 * 200;
        std::vector<float> in ((size_t) total), out ((size_t) total);
        Random r (9); for (auto& x : in) x = 0.5f * (r.nextFloat() - 0.5f);
        AudioBuffer<float> buf (4, 256);
        for (int pos = 0; pos < total; pos += 256)
        {
            for (int i = 0; i < 256; ++i) { buf.setSample (0, i, in[(size_t) (pos + i)]); buf.setSample (1, i, in[(size_t) (pos + i)]); }
            MidiBuffer mb; AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, 256); p.processBlockBypassed (view, mb);
            for (int i = 0; i < 256; ++i) out[(size_t) (pos + i)] = buf.getSample (0, i);
        }
        double e = 0.0, sgl = 0.0;
        for (int i = (int) fs / 2; i < total; ++i) { const double d = out[(size_t) i] - in[(size_t) (i - lat)]; e += d * d; sgl += (double) in[(size_t) i] * in[(size_t) i]; }
        const double errDb = 10.0 * std::log10 (e / sgl + 1e-30);
        std::printf ("  sortie = entree retardee de %d echantillons : ecart %.1f dB\n", lat, errDb);
        CHECK (errDb < -90.0 && p.getBypassParameter() != nullptr, "bypass de l'hote");
    }

    // ------------------------------------------------------------------ interface
    std::printf ("== Interface\n");
    {
        VckProcessor p;
        p.setPlayConfigDetails (2, 2, fs, 480);
        p.prepareToPlay (fs, 480);
        p.presets.load ("Digital Love");
        String err;
        p.loadMidi (outDir.getChildFile ("test.mid"), err);
        setP (p, "source", 0);
        render (p, fs, 1.0, true);
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
        ed->setSize (1240, 920);
        for (int i = 0; i < 30; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
        const char* names[5] = { "interface", "carrier", "auto", "doubler", "effects" };
        for (int pg = 0; pg < 5; ++pg)
        {
            if (auto* ve = dynamic_cast<VckEditor*> (ed.get())) ve->setPage (pg);
            for (int i = 0; i < 10; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto png = File::getCurrentWorkingDirectory().getChildFile ("dist").getChildFile (String ("apercu-") + names[pg] + ".png");
            png.getParentDirectory().createDirectory();
            png.deleteFile();
            FileOutputStream os (png);
            PNGImageFormat().writeImageToStream (img, os);
        }
        if (auto* ve = dynamic_cast<VckEditor*> (ed.get())) { ve->setPage (0); ve->showBrowser (true); }
        for (int i = 0; i < 10; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto png = File::getCurrentWorkingDirectory().getChildFile ("dist").getChildFile ("apercu-presets.png");
            png.deleteFile();
            FileOutputStream os (png);
            PNGImageFormat().writeImageToStream (img, os);
        }
        if (auto* ve = dynamic_cast<VckEditor*> (ed.get())) { ve->showBrowser (false); ve->openClipEditor(); }
        for (int i = 0; i < 10; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto png = File::getCurrentWorkingDirectory().getChildFile ("dist").getChildFile ("apercu-piano-roll.png");
            png.deleteFile();
            FileOutputStream os (png);
            PNGImageFormat().writeImageToStream (img, os);
        }
        std::printf ("  captures : dist/apercu-*.png\n");

        // LINK du doubleur (minuterie du thread message)
        setP (p, "dblVoices", 2); setP (p, "dblLink", 1);
        for (int i = 0; i < 6; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
        const float d2 = p.apvts.getRawParameterValue ("dblDetune2")->load(), d3 = p.apvts.getRawParameterValue ("dblDetune3")->load();
        setP (p, "dblDetune1", 18.f);   // 9 -> 18 cents : les autres voix doublent aussi, en gardant leur signe
        for (int i = 0; i < 6; ++i) MessageManager::getInstance()->runDispatchLoopUntil (20);
        const float n2 = p.apvts.getRawParameterValue ("dblDetune2")->load(), n3 = p.apvts.getRawParameterValue ("dblDetune3")->load();
        std::printf ("  LINK : voix 2 %.1f -> %.1f ct, voix 3 %.1f -> %.1f ct\n", d2, n2, d3, n3);
        CHECK (std::abs (n2 - d2 * 2.f) < 0.3f && std::abs (n3 - d3 * 2.f) < 0.3f, "LINK du doubleur");
        ed.reset();
    }

    std::printf ("== 1.2.1 : fenetre (taille d'ouverture, limites, menu, chevauchements)\n");
    {
        auto pump = [] (int n) { for (int i = 0; i < n; ++i) MessageManager::getInstance()->runDispatchLoopUntil (10); };
        auto snap = [&] (Component& c, const String& name)
        {
            auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
            auto png = File::getCurrentWorkingDirectory().getChildFile ("dist").getChildFile (name);
            png.getParentDirectory().createDirectory();
            png.deleteFile();
            FileOutputStream os (png);
            PNGImageFormat().writeImageToStream (img, os);
        };
        VckProcessor p;
        p.setPlayConfigDetails (2, 2, fs, 480);
        p.prepareToPlay (fs, 480);
        const auto def = VckEditor::validSize (0);
        // 1) ouverture : taille compacte par defaut (75 % = 930 x 690), sauf ecran plus petit
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
        auto* ve = dynamic_cast<VckEditor*> (ed.get());
        CHECK (ve != nullptr, "editeur vck");
        pump (5);
        std::printf ("  ouverture : %d x %d (defaut %d x %d)\n", ed->getWidth(), ed->getHeight(), def.getWidth(), def.getHeight());
        CHECK (def.getWidth() <= 930 && def.getWidth() >= VckEditor::sizeForScale (VckEditor::minScale).getWidth(), "taille par defaut compacte");
        CHECK (ed->getBounds() == def, "ouverture a la taille par defaut");
        // taille du projet gardee a la reouverture (et pas ecrasee pendant la construction)
        ed->setSize (1085, 805);
        ed.reset();
        ed.reset (p.createEditor());
        ve = dynamic_cast<VckEditor*> (ed.get());
        pump (3);
        // (sur un petit ecran, la fenetre est ramenee a ce qui tient, sans perdre la taille du projet)
        const auto expect = VckEditor::validSize (1085);
        std::printf ("  reouverture : %d x %d (projet : 1085 x 805, attendu sur cet ecran : %d x %d)\n",
                     ed->getWidth(), ed->getHeight(), expect.getWidth(), expect.getHeight());
        CHECK (ed->getBounds() == expect && expect.getWidth() <= 1085 && p.editorWidth.load() == 1085, "taille du projet a la reouverture");
        // 2) tailles invalides -> taille par defaut ; limites et proportions tenues
        CHECK (VckEditor::validSize (-5) == def && VckEditor::validSize (99999) == def && VckEditor::validSize (12) == def, "taille invalide -> defaut");
        ed->setBoundsConstrained ({ 0, 0, 100, 100 });
        const auto mn = ed->getBounds();
        ed->setBoundsConstrained ({ 0, 0, 6000, 6000 });
        const auto mx = ed->getBounds();
        std::printf ("  limites : %d x %d -> %d x %d\n", mn.getWidth(), mn.getHeight(), mx.getWidth(), mx.getHeight());
        CHECK (mn.getWidth() >= 868 && mn.getHeight() >= 644 && mx.getWidth() <= 1860 && mx.getHeight() <= 1380, "limites de taille");
        CHECK (std::abs ((float) mn.getWidth() / (float) mn.getHeight() - 1240.f / 920.f) < 0.01f
               && std::abs ((float) mx.getWidth() / (float) mx.getHeight() - 1240.f / 920.f) < 0.01f, "proportions gardees");
        // 3) la taille suit le projet (etat du plugin)
        ed->setSize (1240, 920);
        CHECK (p.editorWidth.load() == 1240, "taille notee dans l'etat");
        // 4) menu : tailles, look, aide, a propos, presets
        int menuOk = 0;
        for (int i = 0; i < VckEditor::numMenuScales; ++i)
        {
            ve->handleMenu (100 + i);
            menuOk += ed->getWidth() == VckEditor::sizeForScale (VckEditor::menuScales[i]).getWidth() ? 1 : 0;
        }
        const int lookBefore = venom::currentLook();
        ve->handleMenu (200 + (lookBefore + 3) % venom::numLooks);
        menuOk += venom::currentLook() == (lookBefore + 3) % venom::numLooks ? 1 : 0;
        ve->handleMenu (200 + lookBefore);
        const bool helpBefore = ve->isHelpEnabled();
        ve->handleMenu (6); menuOk += ve->isHelpEnabled() != helpBefore ? 1 : 0;
        ve->handleMenu (6);
        ve->handleMenu (8); menuOk += ve->isAboutVisible() ? 1 : 0;
        ve->handleMenu (1); menuOk += ve->isBrowserVisible() && ! ve->isAboutVisible() ? 1 : 0;
        ve->showBrowser (false);
        std::printf ("  menu : %d / %d actions verifiees (tailles, look, aide, a propos, presets)\n", menuOk, VckEditor::numMenuScales + 4);
        CHECK (menuOk == VckEditor::numMenuScales + 4, "menu");
        // 5) a chaque taille et sur chaque page : tout est dans la fenetre, aucun controle n'en recouvre un autre
        int problems = 0;
        for (float sc : { 0.70f, 0.75f, 1.0f, 1.5f })
        {
            ve->setScale (sc);
            for (int pg = 0; pg < 5; ++pg)
            {
                ve->setPage (pg);
                std::vector<Component*> vis;
                for (auto* c : ed->getChildren())
                    if (c->isVisible() && c->getWidth() > 0 && c->getHeight() > 0) vis.push_back (c);
                for (auto* c : vis)
                    if (! ed->getLocalBounds().contains (c->getBounds()))
                    {
                        ++problems;
                        std::printf ("    hors fenetre (%.2f, page %d) : %s\n", sc, pg, c->getComponentID().toRawUTF8());
                    }
                for (size_t i = 0; i < vis.size(); ++i)
                    for (size_t j = i + 1; j < vis.size(); ++j)
                    {
                        const auto r = vis[i]->getBounds().getIntersection (vis[j]->getBounds());
                        if (r.getWidth() > 1 && r.getHeight() > 1)
                        {
                            ++problems;
                            std::printf ("    chevauchement (%.2f, page %d) : %s / %s  [%s] [%s]\n", sc, pg,
                                         typeid (*vis[i]).name(), typeid (*vis[j]).name(),
                                         vis[i]->getBounds().toString().toRawUTF8(), vis[j]->getBounds().toString().toRawUTF8());
                        }
                    }
            }
        }
        std::printf ("  4 tailles x 5 pages : %d probleme(s) de placement\n", problems);
        CHECK (problems == 0, "placement a toutes les tailles");
        ve->setPage (0);
        ve->setScale (0.70f); pump (5); snap (*ed, "apercu-taille-70.png");
        ve->setScale (0.75f); pump (5); snap (*ed, "apercu-taille-75-ouverture.png");
        ve->setScale (1.50f); pump (5); snap (*ed, "apercu-taille-150.png");
        ve->setScale (1.0f); ve->handleMenu (8); pump (5); snap (*ed, "apercu-a-propos.png");
        ve->showAbout (false);
        ed.reset();
    }

    std::printf (failures == 0 ? "\nTOUS LES TESTS PASSENT\n" : "\n%d ECHEC(S)\n", failures);
    return failures == 0 ? 0 : 1;
}
