#include "PluginEditor.h"
#ifndef JucePlugin_VersionString
 #define JucePlugin_VersionString "dev"
#endif

#include "UiDraw.h"
using namespace uidraw;

//==============================================================================
// Champs numeriques (BPM, transposition, GATE) : barre fine VENOM, valeur au centre
void VckLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                       juce::Slider::SliderStyle, juce::Slider& s)
{
    using namespace juce;
    auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.f);
    const float rad = r.getHeight() * 0.5f;
    g.setColour (venom::panel);
    g.fillRoundedRectangle (r, rad);
    {
        Graphics::ScopedSaveState ss (g);
        Path clip;
        clip.addRoundedRectangle (r, rad);
        g.reduceClipRegion (clip);
        g.setColour (venom::accent.withAlpha (0.28f));
        g.fillRect (r.withWidth (jmax (0.f, pos - r.getX())));
    }
    g.setColour (s.isMouseOverOrDragging() ? venom::accent : venom::edge);
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.f);
    g.setColour (venom::text);
    g.setFont (venom::font (jlimit (8.f, 15.f, r.getHeight() * 0.44f)));
    g.drawFittedText (venom::lower (s.getTextFromValue (s.getValue())), r.toNearestInt(), Justification::centred, 1, 0.7f);
}

// Poignee de redimensionnement : trois traits fins, discrets, en bas a droite
void VckLookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool dragging)
{
    using namespace juce;
    g.setColour ((over || dragging ? venom::text : venom::dim).withAlpha (over || dragging ? 0.9f : 0.45f));
    const float s = (float) jmin (w, h);
    for (int i = 1; i <= 3; ++i)
    {
        const float d = s * 0.28f * (float) i;
        g.drawLine ((float) w - d, (float) h - 1.5f, (float) w - 1.5f, (float) h - d, 1.f);
    }
}

//==============================================================================
ValueBox::ValueBox (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& t, const juce::String& tip)
    : title (t)
{
    slider.setSliderStyle (juce::Slider::LinearBar);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setSliderSnapsToMousePosition (false);
    slider.setVelocityBasedMode (false);
    slider.setMouseDragSensitivity (300);
    slider.setTooltip (tip);
    slider.getProperties().set ("title", t);
    setTooltip (tip);
    getProperties().set ("title", t);
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    if (auto* prm = s.getParameter (id))
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
}

Segmented::Segmented (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::Colour,
                      const juce::String& tip, juce::StringArray labels)
{
    auto* prm = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id));
    jassert (prm != nullptr);
    if (labels.isEmpty()) labels = prm->choices;
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (labels[i]));
        b->setTooltip (tip);
        b->getProperties().set ("title", prm->getName (40));
        b->onClick = [this, i] { attachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    attachment = std::make_unique<juce::ParameterAttachment> (*prm, [this] (float v)
    {
        const int idx = juce::roundToInt (v);
        for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == idx, juce::dontSendNotification);
    });
    attachment->sendInitialUpdate();
}
void Segmented::resized()
{
    auto r = getLocalBounds();
    const int n = buttons.size();
    if (n == 0) return;
    const int cols = columns > 0 ? columns : n, rows = (n + cols - 1) / cols, gap = 2;
    const int w = (r.getWidth() - gap * (cols - 1)) / cols, h = (r.getHeight() - gap * (rows - 1)) / rows;
    for (int i = 0; i < n; ++i)
        buttons[i]->setBounds (r.getX() + (i % cols) * (w + gap), r.getY() + (i / cols) * (h + gap), w, h);
}

Pill::Pill (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text, const juce::String& tip)
{
    button.setButtonText (text);
    button.setClickingTogglesState (true);
    button.setTooltip (tip);
    button.getProperties().set ("title", text);
    addAndMakeVisible (button);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, id, button);
}

ChoiceBox::ChoiceBox (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& tip)
{
    if (auto* prm = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id)))
    {
        juce::StringArray low;
        for (auto& c : prm->choices) low.add (venom::lower (c));
        box.addItemList (low, 1);
        box.getProperties().set ("title", prm->getName (40));
    }
    box.setTooltip (tip);
    box.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (box);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, id, box);
}

//==============================================================================
VoiceView::VoiceView (VckProcessor& p) : proc (p) { startTimerHz (40); setInterceptsMouseClicks (false, false); }

void VoiceView::timerCallback()
{
    const int n = proc.uiBands.load();
    for (int i = 0; i < n; ++i)
    {
        const float m = proc.uiMod[(size_t) i].load(), o = proc.uiOut[(size_t) i].load();
        mod[(size_t) i] += 0.55f * (m - mod[(size_t) i]);
        out[(size_t) i] += 0.55f * (o - out[(size_t) i]);
        peak[(size_t) i] = std::max (mod[(size_t) i], peak[(size_t) i] * 0.97f);
    }
    inL = std::max (proc.uiInLevel.load(), inL * 0.85f);
    outL = std::max (proc.uiOutLevel.load(), outL * 0.85f);
    sib += 0.4f * (proc.uiUnvoiced.load() - sib);
    repaint();
}

void VoiceView::paint (juce::Graphics& g)
{
    using namespace juce;
    const float s = (float) getWidth() / 768.f;
    auto r = getLocalBounds().toFloat();
    auto meters = r.removeFromRight (44.f * s);
    auto keys = r.removeFromBottom (30.f * s);
    r.removeFromBottom (16.f * s);
    auto plot = r.withTrimmedTop (22.f * s);

    // fond + grille
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (plot.expanded (2.f), 3.f);
    auto yOf = [&] (float db) { return plot.getBottom() - plot.getHeight() * jlimit (0.f, 1.f, (db + 66.f) / 66.f); };
    g.setFont (ui::font (8.5f * s, true));
    for (float db : { -12.f, -24.f, -36.f, -48.f, -60.f })
    {
        const float y = yOf (db);
        g.setColour (ui::edge.withAlpha (0.45f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (ui::dim.withAlpha (0.6f));
        g.drawText (String ((int) db), Rectangle<float> (plot.getRight() - 26.f * s, y - 10.f * s, 24.f * s, 10.f * s), Justification::centredRight);
    }

    const int n = proc.uiBands.load();
    if (n > 0)
    {
        const float bw = plot.getWidth() / (float) n;
        const float gap = jmax (1.f, bw * 0.16f);
        for (int i = 0; i < n; ++i)
        {
            const float x = plot.getX() + (float) i * bw;
            const float dbM = vck::gainToDb (mod[(size_t) i] * 2.4f);
            const float dbO = vck::gainToDb (out[(size_t) i] * 2.4f);
            const float yM = yOf (dbM), yO = yOf (dbO), yP = yOf (vck::gainToDb (peak[(size_t) i] * 2.4f));
            auto bar = Rectangle<float> (x + gap * 0.5f, yM, bw - gap, plot.getBottom() - yM);
            g.setGradientFill (ColourGradient (ui::blue.withAlpha (0.55f), 0, plot.getBottom(), ui::cyan.withAlpha (0.9f), 0, plot.getY(), false));
            g.fillRect (bar);
            g.setColour (Colours::white.withAlpha (0.65f));
            g.fillRect (x + gap * 0.5f, yP - 1.f, bw - gap, 1.5f);
            // sortie du robot : trait lumineux
            if (dbO > -66.f)
            {
                g.setColour (ui::violet.withAlpha (0.35f));
                g.fillRect (x + gap * 0.5f, yO - 3.f, bw - gap, 6.f);
                g.setColour (Colours::white);
                g.fillRect (x + gap * 0.5f, yO - 0.75f, bw - gap, 1.5f);
            }
        }
        // reperes de frequence
        g.setFont (ui::font (9.f * s, true, 0.1f));
        g.setColour (ui::dim);
        const float f0 = proc.uiFreq[0].load(), f1 = proc.uiFreq[(size_t) n - 1].load();
        if (f0 > 0.f && f1 > f0)
            for (float f : { 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
            {
                if (f < f0 || f > f1) continue;
                const float t = std::log (f / f0) / std::log (f1 / f0);
                const float x = plot.getX() + bw * 0.5f + t * (plot.getWidth() - bw);
                g.drawText (f >= 1000.f ? String ((int) (f / 1000.f)) + "k" : String ((int) f),
                            Rectangle<float> (x - 20.f * s, plot.getBottom() + 2.f * s, 40.f * s, 12.f * s), Justification::centred);
            }
    }

    // en-tete : etat de la porteuse
    const int source = (int) proc.apvts.getRawParameterValue ("source")->load();
    auto head = getLocalBounds().toFloat().withTrimmedRight (40.f * s).removeFromTop (18.f * s);
    g.setFont (ui::font (11.f * s, true, 0.12f));
    String left, hint;
    const bool autoOn = proc.uiAutoActive.load();
    if (autoOn && source != 2)
    {
        const float hz = proc.uiPitchHz.load(), tn = proc.uiTargetNote.load();
        const String pre = source == 0 ? u8 ("MIDI > AUTO (pas de note)   ") : String ("AUTO   ");
        left = hz > 0.f ? pre + "VOIX " + noteName (vck::ftom (hz)) + "  " + String (hz, 0) + " Hz   >   ROBOT " + noteName (tn)
                        : pre + u8 ("chante : la porteuse suit ta voix");
    }
    else if (source == 0)
    {
        int cnt = 0;
        for (auto& w : proc.uiNotes) { auto b = w.load(); while (b) { cnt += (int) (b & 1u); b >>= 1; } }
        left = "MIDI   " + String (cnt) + (cnt > 1 ? " notes" : " note");
    }
    else
    {
        left = "SIDECHAIN";
        if (! proc.uiScConnected.load()) hint = u8 ("Active l'entrée sidechain de vck dans ton DAW et envoie-y un synthé");
    }
    g.setColour (ui::text);
    g.drawText (venom::lower (left), head, Justification::centredLeft);
    if (sib > 0.25f)
    {
        g.setColour (ui::cyan.withAlpha (jlimit (0.f, 1.f, sib)));
        g.drawText (venom::lower ("CONSONNE"), head, Justification::centredRight);
    }
    if (hint.isNotEmpty())
    {
        g.setColour (ui::dim);
        g.setFont (ui::font (12.f * s, true, 0.05f));
        g.drawFittedText (venom::lower (hint), plot.reduced (20.f * s).toNearestInt(), Justification::centredTop, 2);
    }

    // clavier : notes de la porteuse (glace) et notes MIDI recues (bleu)
    {
        const int lo = 24, hi = 96;
        int whites = 0;
        for (int k = lo; k <= hi; ++k) if (! MidiMessage::isMidiNoteBlack (k)) ++whites;
        const float ww = keys.getWidth() / (float) whites;
        auto on = [&] (const std::array<std::atomic<uint32_t>, 4>& a, int k) { return (a[(size_t) (k >> 5)].load() >> (k & 31)) & 1u; };
        float x = keys.getX();
        std::vector<std::pair<float, int>> blacks;
        for (int k = lo; k <= hi; ++k)
        {
            if (MidiMessage::isMidiNoteBlack (k)) { blacks.push_back ({ x, k }); continue; }
            auto kr = Rectangle<float> (x, keys.getY(), ww - 1.f, keys.getHeight());
            g.setColour (on (proc.uiNotes, k) ? ui::cyan : (on (proc.uiInNotes, k) ? ui::violet : Colour (0xffc9d2dc).withAlpha (0.82f)));
            g.fillRoundedRectangle (kr, 1.5f);
            if (k % 12 == 0)
            {
                g.setColour (Colours::black.withAlpha (0.55f));
                g.setFont (ui::font (7.5f * s, true));
                g.drawText (venom::lower ("C" + String (k / 12 - 1)), kr.removeFromBottom (11.f * s), Justification::centred);
            }
            x += ww;
        }
        for (auto& b : blacks)
        {
            auto kr = Rectangle<float> (b.first - ww * 0.32f, keys.getY(), ww * 0.64f, keys.getHeight() * 0.6f);
            g.setColour (on (proc.uiNotes, b.second) ? ui::cyan : (on (proc.uiInNotes, b.second) ? ui::violet : Colour (0xff0a0d12)));
            g.fillRoundedRectangle (kr, 1.5f);
        }
    }

    // vu-metres entree / sortie
    auto drawMeter = [&] (Rectangle<float> m, float lv, const String& t)
    {
        auto lab = m.removeFromBottom (12.f * s).withSizeKeepingCentre (24.f * s, 12.f * s);
        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (m, 2.f);
        const float h = m.getHeight() * jlimit (0.f, 1.f, (vck::gainToDb (lv) + 60.f) / 60.f);
        g.setGradientFill (ColourGradient (ui::blue, 0, m.getBottom(), ui::red, 0, m.getY(), false));
        g.fillRoundedRectangle (m.withTop (m.getBottom() - h), 2.f);
        g.setColour (ui::dim);
        g.setFont (ui::font (8.f * s, true));
        g.drawText (venom::lower (t), lab, Justification::centred);
    };
    meters.removeFromLeft (8.f * s);
    drawMeter (meters.removeFromLeft (16.f * s).withTrimmedTop (22.f * s), inL, "IN");
    meters.removeFromLeft (4.f * s);
    drawMeter (meters.removeFromLeft (16.f * s).withTrimmedTop (22.f * s), outL, "OUT");
}

//==============================================================================
MidiRoll::MidiRoll (VckProcessor& p) : proc (p)
{
    startTimerHz (30);
    setTooltip (u8 ("Clip MIDI : glisse un .mid ici. Les notes suivent le tempo du DAW (ou le BPM en FREE). Clic : relancer le clip en mode FREE."));
}

void MidiRoll::timerCallback()
{
    if (proc.clipVersion.load() != version) { version = proc.clipVersion.load(); clip = proc.getClipCopy(); }
    repaint();
}

void MidiRoll::mouseDown (const juce::MouseEvent&) { if (onClick) onClick(); else proc.restartFree = true; }

void MidiRoll::paint (juce::Graphics& g)
{
    using namespace juce;
    const float s = (float) getWidth() / 380.f;
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (r, 3.f);
    if (clip.empty())
    {
        Path border; border.addRoundedRectangle (r.reduced (2.f), 4.f);
        Path dashed; const float dl[] = { 5.f, 4.f };
        PathStrokeType (1.f).createDashedStroke (dashed, border, dl, 2);
        g.setColour ((dropHover ? ui::cyan : ui::dim).withAlpha (0.8f));
        g.fillPath (dashed);
        g.setFont (ui::font (13.f * s, true, 0.15f));
        g.setColour (dropHover ? ui::cyan : ui::text);
        g.drawText (venom::lower (u8 ("GLISSE UN FICHIER .MID ICI")), r.withTrimmedBottom (r.getHeight() * 0.25f), Justification::centred);
        g.setFont (ui::font (10.f * s));
        g.setColour (ui::dim);
        g.drawText (u8 ("ou clique pour écrire tes notes (piano roll)"), r.withTrimmedTop (r.getHeight() * 0.3f), Justification::centred);
        return;
    }
    const double L = clip.lengthBeats;
    int lo = 127, hi = 0;
    for (auto& n : clip.notes) { lo = std::min (lo, n.note); hi = std::max (hi, n.note); }
    lo -= 2; hi += 2;
    auto plot = r.reduced (4.f).withTrimmedTop (14.f * s);
    const float nh = plot.getHeight() / (float) (hi - lo + 1);
    auto xOf = [&] (double b) { return plot.getX() + (float) (b / L) * plot.getWidth(); };

    for (int b = 0; b <= (int) L; ++b)
    {
        const bool bar = b % 4 == 0;
        g.setColour (ui::edge.withAlpha (bar ? 0.9f : 0.35f));
        g.drawVerticalLine ((int) xOf (b), plot.getY(), plot.getBottom());
        if (bar && b < (int) L)
        {
            g.setColour (ui::dim);
            g.setFont (ui::font (8.f * s, true));
            g.drawText (String (b / 4 + 1), Rectangle<float> (xOf (b) + 2.f, r.getY() + 2.f, 20.f, 11.f * s), Justification::centredLeft);
        }
    }
    const float pb = proc.playBeat.load();
    for (auto& n : clip.notes)
    {
        auto nr = Rectangle<float> (xOf (n.start), plot.getBottom() - (float) (n.note - lo + 1) * nh,
                                    jmax (2.f, xOf (n.start + n.len) - xOf (n.start) - 1.f), jmax (2.f, nh - 1.f));
        const bool playing = pb >= 0.f && pb >= (float) n.start && pb < (float) (n.start + n.len);
        g.setColour ((playing ? ui::red : ui::cyan.interpolatedWith (ui::blue, 1.f - n.vel)).withAlpha (playing ? 1.f : 0.85f));
        g.fillRoundedRectangle (nr, 1.5f);
    }
    if (pb >= 0.f)
    {
        const float x = xOf (pb);
        g.setColour (ui::red.withAlpha (0.25f));
        g.fillRect (x - 3.f, plot.getY(), 6.f, plot.getHeight());
        g.setColour (ui::red);
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
    }
    g.setColour (ui::text);
    g.setFont (ui::font (9.f * s, true, 0.08f));
    g.drawText (venom::lower (clip.name) + "  -  " + String ((int) (L / 4)) + " mes.  " + String ((int) clip.notes.size()) + " notes",
                Rectangle<float> (r.getX() + 30.f * s, r.getY() + 1.f, r.getWidth() - 34.f * s, 12.f * s), Justification::centredRight);
    if (dropHover)
    {
        g.setColour (ui::cyan.withAlpha (0.25f));
        g.fillRoundedRectangle (r, 3.f);
    }
}

//==============================================================================

//==============================================================================
void PitchGraph::paint (juce::Graphics& g)
{
    using namespace juce;
    auto r = getLocalBounds().toFloat();
    const float s = (float) getWidth() / 460.f;
    g.setColour (Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (r, 3.f);
    const int N = VckProcessor::pitchHist, w0 = proc.uiPitchWrite.load();
    // centre de la vue : suit doucement la voix
    float sum = 0.f; int cnt = 0;
    for (int i = 0; i < N; ++i) { const float v = proc.uiPitchIn[(size_t) i].load(); if (v > 0.f) { sum += v; ++cnt; } }
    if (cnt > 0) centre += 0.15f * (sum / (float) cnt - centre);
    const float span = 14.f, lo = std::round (centre) - span * 0.5f;
    auto plot = r.reduced (4.f).withTrimmedLeft (30.f * s);
    auto yOf = [&] (float m) { return plot.getBottom() - (m - lo) / span * plot.getHeight(); };
    const int key = (int) proc.apvts.getRawParameterValue ("key")->load(), scale = (int) proc.apvts.getRawParameterValue ("scale")->load();
    const int mask = vck::scales::mask (scale == 0 || scale == 8 ? 1 : scale);
    for (int m = (int) std::ceil (lo); m <= (int) (lo + span); ++m)
    {
        const bool inScale = (mask >> (((m - key) % 12 + 12) % 12)) & 1;
        const float y = yOf ((float) m);
        g.setColour ((inScale ? ui::edge.brighter (0.4f) : ui::edge).withAlpha (inScale ? 0.8f : 0.3f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        if (inScale)
        {
            g.setColour (((m - key) % 12 + 12) % 12 == 0 ? ui::green : ui::dim);
            g.setFont (ui::font (8.5f * s, true));
            g.drawText (venom::lower (noteName ((float) m)), Rectangle<float> (r.getX() + 2.f, y - 6.f, 28.f * s, 12.f), Justification::centredLeft);
        }
    }
    const float dx = plot.getWidth() / (float) (N - 1);
    auto drawLine = [&] (const std::array<std::atomic<float>, VckProcessor::pitchHist>& a, Colour c, float th)
    {
        Path p; bool open = false;
        for (int i = 0; i < N; ++i)
        {
            const float v = a[(size_t) ((w0 + i) % N)].load();
            const float x = plot.getX() + (float) i * dx;
            if (v <= 0.f || v < lo - 2.f || v > lo + span + 2.f) { open = false; continue; }
            const float y = jlimit (plot.getY(), plot.getBottom(), yOf (v));
            if (! open) { p.startNewSubPath (x, y); open = true; } else p.lineTo (x, y);
        }
        g.setColour (c);
        g.strokePath (p, PathStrokeType (th, PathStrokeType::curved, PathStrokeType::rounded));
    };
    drawLine (proc.uiPitchIn, ui::dim.withAlpha (0.9f), 1.4f * s);
    drawLine (proc.uiPitchOut, ui::green, 2.4f * s);
    g.setFont (ui::font (9.f * s, true, 0.1f));
    g.setColour (ui::dim);
    g.drawText (u8 ("gris : ta voix    bleu : note du robot"), plot.reduced (6.f).removeFromBottom (14.f * s), Justification::bottomRight);
}

//==============================================================================
void BankView::paint (juce::Graphics& g)
{
    using namespace juce;
    auto r = getLocalBounds().toFloat();
    const float s = (float) getWidth() / 456.f;
    g.setColour (Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (r, 3.f);
    auto plot = r.reduced (6.f).withTrimmedBottom (14.f * s);
    auto xOf = [&] (float f) { return plot.getX() + plot.getWidth() * std::log (f / 30.f) / std::log (20000.f / 30.f); };
    g.setFont (ui::font (8.5f * s, true));
    for (float f : { 50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f })
    {
        const float x = xOf (f);
        g.setColour (ui::edge.withAlpha (0.5f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (ui::dim);
        g.drawText (f >= 1000.f ? String ((int) (f / 1000.f)) + "k" : String ((int) f), Rectangle<float> (x - 16.f, plot.getBottom() + 1.f, 32.f, 12.f * s), Justification::centred);
    }
    const int n = proc.uiBands.load();
    if (n < 2) return;
    const float sharp = proc.apvts.getRawParameterValue ("sharp")->load();
    const float f0 = proc.uiFreq[0].load(), f1 = proc.uiFreq[(size_t) n - 1].load();
    if (f0 <= 0.f || f1 <= f0) return;
    const float spacing = std::log2 (f1 / f0) / (float) (n - 1);
    const float bw = spacing * (1.3f - 0.5f * sharp);
    for (int i = 0; i < n; ++i)
    {
        const float fc = proc.uiFreq[(size_t) i].load();
        const float lvl = jlimit (0.f, 1.f, (vck::gainToDb (proc.uiMod[(size_t) i].load() * 2.4f) + 60.f) / 60.f);
        Path p;
        for (int k = 0; k <= 40; ++k)
        {
            const float o = ((float) k / 40.f - 0.5f) * bw * 4.f;
            const float x = 2.f * o / bw;
            const float mag = 1.f / std::sqrt (1.f + std::pow (x * x, 4.f));   // Butterworth 8e ordre
            const float px = xOf (fc * std::exp2 (o)), py = plot.getBottom() - mag * plot.getHeight() * (0.25f + 0.7f * lvl);
            if (k == 0) p.startNewSubPath (px, plot.getBottom()); 
            p.lineTo (px, py);
        }
        p.lineTo (xOf (fc * std::exp2 (bw * 2.f)), plot.getBottom());
        p.closeSubPath();
        const auto c = (i & 1) ? ui::cyan : ui::violet;
        g.setColour (c.withAlpha (0.10f + 0.25f * lvl));
        g.fillPath (p);
        g.setColour (c.withAlpha (0.5f + 0.4f * lvl));
        g.strokePath (p, PathStrokeType (1.f));
    }
}

//==============================================================================
PresetBrowser::PresetBrowser (VckProcessor& p) : proc (p)
{
    search.setTextToShowWhenEmpty (u8 ("rechercher un preset…"), venom::dim);
    search.setFont (venom::font (15.f));
    search.onTextChange = [this] { rebuildTiles(); };
    addAndMakeVisible (search);
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    saveBtn.onClick = [this] { if (onSave) onSave(); };
    importBtn.onClick = [this] { if (onImport) onImport(); };
    folderBtn.onClick = [this] { proc.presets.openFolder(); };
    exportBtn.onClick = [this] { if (onExport) onExport(); };
    closeBtn.setButtonText (u8 ("fermer"));
    folderBtn.setButtonText (u8 ("dossier"));
    saveBtn.setTooltip (u8 ("Sauve le réglage actuel comme preset utilisateur."));
    exportBtn.setTooltip (u8 ("Exporte le réglage actuel dans un fichier .preset, où tu veux (pour le partager)."));
    importBtn.setTooltip (u8 ("Importe des fichiers .preset (copiés dans ton dossier de presets)."));
    folderBtn.setTooltip (u8 ("Ouvre le dossier des presets (Documents/vck/Presets)."));
    for (auto* b : { &closeBtn, &saveBtn, &importBtn, &folderBtn, &exportBtn }) addAndMakeVisible (b);
    closeBtn.setToggleState (true, juce::dontSendNotification);
    viewport.setViewedComponent (&tileHolder, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    addAndMakeVisible (viewport);
    refresh();
}

void PresetBrowser::syncSelection()
{
    const auto cur = proc.presets.getCurrent();
    for (auto* t : tiles) t->setToggleState (t->getName() == cur, juce::dontSendNotification);
}

void PresetBrowser::refresh()
{
    catBtns.clear();
    juce::StringArray cats { "TOUS" };
    for (auto& [c, names] : proc.presets.getFactoryByCategory()) cats.add (c);
    if (! proc.presets.getUserNames().isEmpty()) cats.add ("MES PRESETS");
    if (! cats.contains (category)) category = "TOUS";
    for (auto& c : cats)
    {
        auto* b = catBtns.add (new juce::TextButton (c));
        b->getProperties().set ("tab", true);
        b->setToggleState (c == category, juce::dontSendNotification);
        b->onClick = [this, c] { category = c; for (auto* x : catBtns) x->setToggleState (x->getButtonText() == c, juce::dontSendNotification); rebuildTiles(); };
        addAndMakeVisible (b);
    }
    rebuildTiles();
}

namespace
{
    // tuile de preset : clic = charger ; clic droit (preset utilisateur) = renommer / supprimer
    struct PresetTile : juce::TextButton
    {
        std::function<void()> onRightClick;
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
            juce::TextButton::mouseDown (e);
        }
    };
}

void PresetBrowser::rebuildTiles()
{
    tiles.clear();
    const auto q = search.getText().trim().toLowerCase();
    auto addTile = [&] (const juce::String& name, const juce::String& cat, bool user)
    {
        if (category != "TOUS" && category != cat) return;
        if (q.isNotEmpty() && ! name.toLowerCase().contains (q) && ! proc.presets.getInfo (name).toLowerCase().contains (q)) return;
        auto* b = new PresetTile();
        tiles.add (b);
        b->setName (name);
        b->setButtonText (name);
        b->setToggleState (name == proc.presets.getCurrent(), juce::dontSendNotification);
        b->setTooltip (user ? u8 ("Preset utilisateur. Clic droit : renommer, supprimer.") : proc.presets.getInfo (name));
        b->getProperties().set ("title", name);
        b->setColour (juce::TextButton::buttonOnColourId, venom::accent);
        b->onClick = [this, name]
        {
            proc.presets.load (name);
            syncSelection();
        };
        if (user)
            b->onRightClick = [this, name, b] { userPresetMenu (name, b); };
        tileHolder.addAndMakeVisible (b);
    };
    for (auto& [c, names] : proc.presets.getFactoryByCategory())
        for (auto& n : names) addTile (n, c, false);
    for (auto& n : proc.presets.getUserNames()) addTile (n, "MES PRESETS", true);
    resized();
}

void PresetBrowser::userPresetMenu (const juce::String& name, juce::Component* target)
{
    juce::PopupMenu m;
    m.addSectionHeader (name);
    m.addItem (1, u8 ("renommer…"));
    m.addItem (2, u8 ("supprimer (corbeille)"));
    juce::Component::SafePointer<PresetBrowser> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [safe, name] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto file = PresetManager::getDirectory().getChildFile (name + ".preset");
        if (r == 2)
        {
            const bool wasCurrent = safe->proc.presets.getCurrent() == name;
            const auto keep = safe->proc.presets.getCurrent();
            if (safe->proc.presets.remove (name))
            {
                if (! wasCurrent) safe->proc.presets.setCurrentName (keep);   // remove() revient au 1er preset : seulement si c'etait le courant
                if (safe->onMessage) safe->onMessage (u8 ("preset supprimé (dans la corbeille) : ") + name);
            }
            else if (safe->onMessage) safe->onMessage (u8 ("impossible de supprimer ") + name);
            safe->refresh();
            return;
        }
        auto* w = new juce::AlertWindow (u8 ("renommer le preset"), u8 ("nouveau nom :"), juce::MessageBoxIconType::NoIcon, safe.getComponent());
        w->addTextEditor ("name", name);
        w->addButton ("ok", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("annuler", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, name, file] (int res)
        {
            if (res != 1 || safe == nullptr) return;
            const auto n = juce::File::createLegalFileName (w->getTextEditorContents ("name").trim());
            auto dest = file.getSiblingFile (n + ".preset");
            juce::String msg;
            if (n.isEmpty() || n == name) return;
            if (safe->proc.presets.isFactory (n) || dest.exists()) msg = u8 ("ce nom existe déjà : ") + n;
            else if (file.moveFileTo (dest))
            {
                if (safe->proc.presets.getCurrent() == name) safe->proc.presets.setCurrentName (n);
                msg = u8 ("preset renommé : ") + n;
            }
            else msg = u8 ("impossible de renommer ") + name;
            if (safe->onMessage) safe->onMessage (msg);
            safe->refresh();
        }), true);
    });
}

void PresetBrowser::resized()
{
    const float s = (float) getWidth() / 1240.f;
    auto px = [s] (float v) { return juce::roundToInt (v * s); };
    panel = getLocalBounds().reduced (px (60), px (24));
    auto a = panel.reduced (px (18)).withTrimmedTop (px (26));
    auto top = a.removeFromTop (px (36));
    closeBtn.setBounds (top.removeFromRight (px (100)));
    top.removeFromRight (px (8));
    folderBtn.setBounds (top.removeFromRight (px (90)));
    exportBtn.setBounds (top.removeFromRight (px (76)));
    importBtn.setBounds (top.removeFromRight (px (80)));
    saveBtn.setBounds (top.removeFromRight (px (70)));
    top.removeFromRight (px (12));
    search.setBounds (top);
    a.removeFromTop (px (12));
    auto left = a.removeFromLeft (px (200));
    for (auto* b : catBtns) { b->setBounds (left.removeFromTop (px (34))); left.removeFromTop (px (4)); }
    a.removeFromLeft (px (16));
    tileArea = a;
    viewport.setBounds (a);
    const int cols = 3, th = px (38), gap = px (8), sb = viewport.getScrollBarThickness() + px (4);
    const int rows = (tiles.size() + cols - 1) / cols;
    const int contentH = juce::jmax (a.getHeight(), rows * (th + gap));
    const int cw = a.getWidth() - (contentH > a.getHeight() ? sb : 0);
    const int tw = (cw - gap * (cols - 1)) / cols;
    tileHolder.setBounds (0, 0, cw, contentH);
    for (int i = 0; i < tiles.size(); ++i)
        tiles[i]->setBounds ((i % cols) * (tw + gap), (i / cols) * (th + gap), tw, th);
}

void PresetBrowser::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.82f));
    const float s = (float) getWidth() / 1240.f;
    venom::drawPanel (g, panel.toFloat(), s);
    venom::drawPanelTitle (g, panel.toFloat(), "presets", s);
    if (tiles.isEmpty())
    {
        g.setColour (venom::dim);
        g.setFont (venom::font (13.f * s));
        g.drawText (u8 ("aucun preset ne correspond."), tileArea, juce::Justification::centredTop);
    }
}
