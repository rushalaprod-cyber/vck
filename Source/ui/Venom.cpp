#include "Venom.h"
#include <BinaryData.h>

namespace venom
{
//==============================================================================
// looks et couleurs (formule de ravenn ui::applyTheme, styles 7 a 18)
static int lookIndex = 0;

juce::Colour lookAccent (int i)
{
    static const juce::uint32 c[numLooks] = { 0xff8163ea, 0xffdcdce4, 0xffd8333c, 0xff86f25a,
                                              0xff4a7dff, 0xffff7a3c, 0xffd6b26c, 0xff8fe0ff,
                                              0xffc8ff2e, 0xffff2d55, 0xffc86bff, 0xff2fe0c0 };
    return juce::Colour (c[juce::jlimit (0, numLooks - 1, i)]);
}

const char* lookName (int i)
{
    static const char* n[numLooks] = { "raven", "silver", "blood", "venom", "abyss", "ember",
                                       "gold", "ice", "toxic", "carnage", "nebula", "petrol" };
    return n[juce::jlimit (0, numLooks - 1, i)];
}

int currentLook() { return lookIndex; }

void setLook (int i)
{
    using juce::Colour;
    lookIndex = juce::jlimit (0, numLooks - 1, i);
    const Colour a = lookAccent (lookIndex);
    bg = Colour (0xff000000); panel = Colour (0xff0b0b0d); edge = Colour (0xff232328); track = Colour (0xff1c1c22);
    if (lookIndex >= 8)
    {   // ravenn 2.8 : les nouveaux looks teintent legerement la matiere noire
        bg = bg.interpolatedWith (a, 0.025f); panel = panel.interpolatedWith (a, 0.05f);
        edge = edge.interpolatedWith (a, 0.18f); track = track.interpolatedWith (a, 0.08f);
    }
    text = Colour (0xffecebef); dim = Colour (0xff8a8a94);
    accent = a;
    cyan = a.interpolatedWith (juce::Colours::white, 0.35f);
    green = a.interpolatedWith (juce::Colours::white, 0.2f);
}

void overrideColours (juce::Colour a, juce::Colour b, juce::Colour t)
{
    if (! a.isTransparent()) { accent = a; cyan = a.interpolatedWith (juce::Colours::white, 0.35f); green = a.interpolatedWith (juce::Colours::white, 0.2f); }
    if (! b.isTransparent()) bg = b;
    if (! t.isTransparent()) text = t;
}

static juce::File lookFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("vck").getChildFile ("appearance.xml");
}

void loadLook()
{
    if (auto x = juce::XmlDocument::parse (lookFile())) setLook (x->getIntAttribute ("look", 0));
    else setLook (0);
}

void saveLook()
{
    juce::XmlElement x ("APPEARANCE");
    x.setAttribute ("look", lookIndex);
    lookFile().getParentDirectory().createDirectory();
    x.writeTo (lookFile());
}

//==============================================================================
juce::String lower (const juce::String& s)
{
    juce::String out;
    out.preallocateBytes (s.getNumBytesAsUTF8() + 4);
    for (auto p = s.getCharPointer(); ! p.isEmpty();)
    {
        auto c = p.getAndAdvance();
        if (c >= 'A' && c <= 'Z') c += 32;
        else if (c >= 0xC0 && c <= 0xDE && c != 0xD7) c += 32;
        else if (c == 0x152) c = 0x153;
        else if (c == 0x178) c = 0xFF;
        out += juce::String::charToString (c);
    }
    return out;
}

juce::Typeface::Ptr aldine()
{
    static juce::Typeface::Ptr tf = juce::Typeface::createSystemTypefaceFor (BinaryData::aldine_otf, BinaryData::aldine_otfSize);
    return tf;
}

juce::Font font (float h, bool bold, float kerning)
{
    if (h < 15.5f * uiScale) { h *= 0.93f; kerning = juce::jmax (kerning, 0.04f); }
    if (auto tf = aldine())
        return juce::Font (juce::FontOptions (tf).withHeight (juce::jmax (6.f, h * 0.98f)).withKerningFactor (kerning * 0.6f));
    return juce::Font (juce::FontOptions (juce::jmax (6.f, h), bold ? juce::Font::bold : juce::Font::plain).withKerningFactor (kerning));
}

//==============================================================================
// ravenn ui::drawVenomKnob (sans le zoom, retire de toute la suite)
void drawKnob (juce::Graphics& g, juce::Rectangle<float> b, float pos, float zero, float a0, float a1, juce::Colour acc, float glow)
{
    using namespace juce;
    const float r = b.getWidth() * 0.5f;
    const auto c = b.getCentre();
    const float lw = jmax (1.6f, r * 0.05f);
    const float tr = r * 0.92f;
    Path trk; trk.addCentredArc (c.x, c.y, tr, tr, 0.f, a0, a1, true);
    g.setColour (Colour (0xff1f1f25));
    g.strokePath (trk, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
    const float az = a0 + zero * (a1 - a0), ap = a0 + pos * (a1 - a0);
    if (std::abs (ap - az) > 0.002f)
    {
        Path v; v.addCentredArc (c.x, c.y, tr, tr, 0.f, jmin (az, ap), jmax (az, ap), true);
        if (glow > 0.f)
        {
            g.setColour (acc.withAlpha (0.16f * glow));
            g.strokePath (v, PathStrokeType (lw * 3.2f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setColour (acc);
        g.strokePath (v, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
    }
    const float kr = r * 0.72f;
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillEllipse (Rectangle<float> (kr * 2.f, kr * 2.f).withCentre (c.translated (0, kr * 0.08f)));
    g.setGradientFill (ColourGradient (Colour (0xff3a3a42).brighter (0.12f * glow), c.x - kr * 0.2f, c.y - kr * 0.44f, Colour (0xff0c0c0e), c.x + kr * 0.5f, c.y + kr, true));
    g.fillEllipse (Rectangle<float> (kr * 2.f, kr * 2.f).withCentre (c));
    g.setColour (Colour (0xff2c2c33));
    g.drawEllipse (Rectangle<float> (kr * 2.f, kr * 2.f).withCentre (c), 1.f);
    g.setColour (Colours::black.withAlpha (0.45f));
    for (int i = 0; i < 48; ++i)
    {
        const float a = (float) i * MathConstants<float>::twoPi / 48.f;
        g.drawLine ({ c.getPointOnCircumference (kr * 0.97f, a), c.getPointOnCircumference (kr * 0.86f, a) }, jmax (0.6f, r * 0.016f));
    }
    const float cr = kr * 0.75f;
    g.setColour (Colour (0xff16161a));
    g.fillEllipse (Rectangle<float> (cr * 2.f, cr * 2.f).withCentre (c));
    g.setColour (Colour (0xff26262c));
    g.drawEllipse (Rectangle<float> (cr * 2.f, cr * 2.f).withCentre (c), 1.f);
    const auto dp = c.getPointOnCircumference (cr * 0.78f, ap);
    g.setColour (acc);
    g.fillEllipse (Rectangle<float> (r * 0.09f, r * 0.09f).withCentre (dp));
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> a, float s)
{
    const float rad = 10.f * s;
    g.setColour (juce::Colour (0xff070708).withAlpha (0.96f));
    g.fillRoundedRectangle (a, rad);
    g.setColour (juce::Colour (0xff1c1c21));
    g.drawRoundedRectangle (a.reduced (0.5f), rad, 1.f);
}

void drawPanelTitle (juce::Graphics& g, juce::Rectangle<float> a, const juce::String& t, float s)
{
    auto r = a.reduced (14.f * s, 10.f * s).removeFromTop (16.f * s);
    g.setColour (text.withAlpha (0.92f));
    g.setFont (font (14.f * s));
    g.drawText (lower (t), r, juce::Justification::centredLeft);
}

void drawBackground (juce::Graphics& g, juce::Rectangle<float> a, juce::Point<float> vp, float s)
{
    using namespace juce;
    g.setColour (bg);
    g.fillRect (a);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.022f), vp.x, vp.y, Colours::transparentWhite, vp.x + a.getWidth() * 0.4f, vp.y, true));
    g.fillRect (a);
    const float floorY = vp.y + a.getHeight() * 0.17f, ceilY = vp.y - a.getHeight() * 0.17f;
    for (int i = -12; i <= 12; ++i)
    {
        const float bx = vp.x + (float) i * a.getWidth() * 0.094f;
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.0f), 0, floorY, Colours::white.withAlpha (0.04f), 0, a.getBottom(), false));
        g.drawLine (vp.x + (float) i * 14.f * s, floorY, bx, a.getBottom(), 1.f);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.0f), 0, ceilY, Colours::white.withAlpha (0.018f), 0, a.getY(), false));
        g.drawLine (vp.x + (float) i * 14.f * s, ceilY, bx, a.getY(), 1.f);
    }
    for (int j = 1; j <= 9; ++j)
    {
        const float z = std::pow ((float) j / 9.f, 2.2f);
        g.setColour (Colours::white.withAlpha (0.006f + 0.018f * z));
        g.drawHorizontalLine (roundToInt (floorY + (a.getBottom() - floorY) * z), a.getX(), a.getRight());
        g.setColour (Colours::white.withAlpha (0.004f + 0.01f * z));
        g.drawHorizontalLine (roundToInt (ceilY - (ceilY - a.getY()) * z), a.getX(), a.getRight());
    }
}

juce::Path rMark()
{
    juce::Path p;
    p.addEllipse (242.f, 242.f, 1448.f, 1448.f);
    p.addEllipse (476.f, 476.f, 980.f, 980.f);
    p.startNewSubPath (734.f, 619.f);
    p.lineTo (942.f, 619.f);
    p.lineTo (946.f, 757.f);
    p.cubicTo (995.f, 640.f, 1090.f, 590.f, 1197.f, 609.f);
    p.lineTo (1197.f, 818.f);
    p.cubicTo (1050.f, 805.f, 952.f, 840.f, 952.f, 1000.f);
    p.lineTo (952.f, 1326.f);
    p.lineTo (734.f, 1326.f);
    p.closeSubPath();
    p.setUsingNonZeroWinding (false);
    return p;
}

//==============================================================================
LookAndFeel::LookAndFeel()
{
    if (auto tf = aldine()) setDefaultSansSerifTypeface (tf);
    applyColours();
}

void LookAndFeel::applyColours()
{
    using namespace juce;
    setColour (ResizableWindow::backgroundColourId, bg);
    setColour (Label::textColourId, text);
    setColour (Slider::rotarySliderFillColourId, accent);
    setColour (ComboBox::backgroundColourId, panel);
    setColour (ComboBox::outlineColourId, edge);
    setColour (ComboBox::textColourId, text);
    setColour (ComboBox::arrowColourId, dim);
    setColour (PopupMenu::backgroundColourId, Colour (0xff0e0e11));
    setColour (PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.35f));
    setColour (PopupMenu::textColourId, text);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (PopupMenu::headerTextColourId, dim);
    setColour (TextButton::buttonColourId, panel);
    setColour (TextButton::buttonOnColourId, accent);
    setColour (TextButton::textColourOffId, text.withAlpha (0.8f));
    setColour (TextButton::textColourOnId, Colours::white);
    setColour (TooltipWindow::backgroundColourId, Colour (0xff0e0e11));
    setColour (TooltipWindow::textColourId, text);
    setColour (TooltipWindow::outlineColourId, edge);
    setColour (AlertWindow::backgroundColourId, Colour (0xff0e0e11));
    setColour (AlertWindow::textColourId, text);
    setColour (AlertWindow::outlineColourId, edge);
    setColour (TextEditor::backgroundColourId, bg);
    setColour (TextEditor::textColourId, text);
    setColour (TextEditor::outlineColourId, edge);
    setColour (TextEditor::focusedOutlineColourId, accent);
    setColour (TextEditor::highlightColourId, accent.withAlpha (0.4f));
    setColour (CaretComponent::caretColourId, accent);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                    float startAngle, float endAngle, juce::Slider& slider)
{
    using namespace juce;
    const float size = (float) jmin (w, h);
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).withSizeKeepingCentre (size, size).reduced (size * 0.05f);
    if (b.getWidth() < 16.f) return;
    float zero = 0.f;
    if (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0) zero = (float) slider.valueToProportionOfLength (0.0);
    if (slider.getProperties().contains ("zeroAt")) zero = (float) slider.valueToProportionOfLength ((double) slider.getProperties()["zeroAt"]);
    // potard a paliers : la position affichee est celle de la valeur reellement jouee
    if (slider.getProperties().contains ("snapDisplay"))
        pos = (float) slider.valueToProportionOfLength (slider.snapValue (slider.getValue(), Slider::notDragging));
    const auto acc = slider.findColour (Slider::rotarySliderFillColourId);
    drawKnob (g, b, pos, zero, startAngle, endAngle, acc, slider.isMouseButtonDown() ? 1.f : (slider.isMouseOver() ? 0.35f : 0.f));

    // graduations des paliers (pitch) : petits traits a l'exterieur de l'arc
    if (auto* steps = slider.getProperties()["steps"].getArray())
    {
        const auto c = b.getCentre();
        const float r = b.getWidth() * 0.5f;
        for (auto& v : *steps)
        {
            const float p = (float) (double) v;
            const float a = startAngle + p * (endAngle - startAngle);
            g.setColour ((std::abs (p - pos) < 0.004f ? acc : dim).withAlpha (std::abs (p - pos) < 0.004f ? 1.f : 0.45f));
            g.drawLine ({ c.getPointOnCircumference (r * 0.985f, a), c.getPointOnCircumference (r * 1.05f, a) }, jmax (1.f, r * 0.02f));
        }
    }
    // retour visuel du palier : bref eclair quand la valeur change de palier
    const float flash = (float) slider.getProperties().getWithDefault ("flash", 0.f);
    if (flash > 0.01f)
    {
        const auto c = b.getCentre();
        const float r = b.getWidth() * 0.5f * 0.92f;
        g.setColour (acc.withAlpha (0.35f * flash));
        g.drawEllipse (Rectangle<float> (r * 2.f, r * 2.f).withCentre (c), jmax (2.f, r * 0.08f));
    }
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hover, bool down)
{
    using namespace juce;
    auto r = b.getLocalBounds().toFloat().reduced (3.f);
    const auto acc = b.findColour (TextButton::buttonOnColourId);
    const float alpha = b.isEnabled() ? 1.f : 0.35f;
    // onglets discrets ; pastilles arrondies ; actif = accent plein (ravenn VENOM)
    if (b.getProperties().contains ("tab"))
    {
        if (b.getToggleState() || hover)
        {
            g.setColour (Colour (0xff1a1a1e).withAlpha (b.getToggleState() ? 1.f : 0.6f));
            g.fillRoundedRectangle (r, jmin (8.f, r.getHeight() * 0.3f));
        }
        return;
    }
    const float pr = r.getHeight() * 0.5f;
    if (b.getToggleState())
    {
        g.setColour (acc.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (r, pr);
    }
    else
    {
        g.setColour (Colour (0xff0e0e11).brighter (hover ? 0.25f : 0.f).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (r, pr);
        g.setColour ((hover ? acc.withAlpha (0.7f) : Colour (0xff2e2e35)).withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (r.reduced (0.5f), pr, 1.f);
    }
    if (down) { g.setColour (Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (r, pr); }
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    using namespace juce;
    if (b.getProperties().contains ("icon"))
    {
        // fleche courbe (undo vers la gauche, redo vers la droite) : ravenn 2.3
        const bool redo = b.getProperties()["icon"].toString() == "redo";
        auto r = b.getLocalBounds().toFloat().reduced ((float) b.getHeight() * 0.28f);
        const float sz = jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (sz, sz);
        Path p;
        const float cx = r.getCentreX(), cy = r.getCentreY() + sz * 0.08f, rad = sz * 0.34f;
        p.addCentredArc (cx, cy, rad, rad, 0.f, redo ? -1.9f : 1.9f, redo ? 1.2f : -1.2f, true);
        g.setColour ((b.isEnabled() ? text : dim).withMultipliedAlpha (b.isEnabled() ? 0.9f : 0.45f));
        g.strokePath (p, PathStrokeType (jmax (1.4f, sz * 0.09f), PathStrokeType::curved, PathStrokeType::rounded));
        const auto tip = Point<float> (cx, cy).getPointOnCircumference (rad, redo ? -1.9f : 1.9f);
        const float dir = redo ? -1.f : 1.f, hh = sz * 0.2f;
        Path head;
        head.addTriangle (tip.x - dir * hh * 0.15f, tip.y - hh, tip.x + dir * hh * 1.05f, tip.y - hh * 0.05f, tip.x - dir * hh * 0.1f, tip.y + hh * 0.85f);
        g.fillPath (head);
        return;
    }
    const bool tab = b.getProperties().contains ("tab");
    auto c = tab ? (b.getToggleState() ? text : dim)
                 : (b.getToggleState() ? (b.findColour (TextButton::buttonOnColourId).getPerceivedBrightness() > 0.45f ? Colours::black : Colours::white)
                                       : text.withAlpha (0.85f));
    g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.f : 0.4f));
    const float h = (float) b.getHeight();
    auto f = font (jlimit (8.f, 16.f, h * (tab ? 0.42f : 0.38f)), false, 0.02f);
    const auto t = lower (b.getButtonText());
    const int padX = jmax (4, roundToInt (h * 0.22f));
    const float avail = (float) b.getWidth() - 2.f * (float) padX;
    GlyphArrangement ga; ga.addLineOfText (f, t, 0.f, 0.f);
    const float tw = ga.getBoundingBox (0, -1, true).getWidth();
    if (tw > avail && tw > 0.f) f = f.withHeight (jmax (7.f, f.getHeight() * avail / tw));
    g.setFont (f);
    g.drawFittedText (t, b.getLocalBounds().reduced (padX, 1), Justification::centred, 1, 0.8f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    using namespace juce;
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (3.f);
    const float rad = jmin (7.f, r.getHeight() * 0.3f);
    g.setColour (Colour (0xff0e0e11));
    g.fillRoundedRectangle (r, rad);
    g.setColour (box.isMouseOver (true) ? accent.withAlpha (0.8f) : Colour (0xff2e2e35));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.f);
    Path arrow;
    const float ax = r.getRight() - r.getHeight() * 0.5f - 6.f, ay = r.getCentreY();
    const float as = jmax (3.f, r.getHeight() * 0.12f);
    arrow.startNewSubPath (ax - as, ay - as * 0.5f);
    arrow.lineTo (ax, ay + as * 0.5f);
    arrow.lineTo (ax + as, ay - as * 0.5f);
    g.setColour (dim);
    g.strokePath (arrow, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (box.getLocalBounds().reduced (box.getHeight() / 2, 1).withTrimmedRight (box.getHeight() / 3));
    label.setFont (getComboBoxFont (box));
}

juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox& b) { return font (juce::jlimit (9.f, 18.f, (float) b.getHeight() * 0.42f), true); }
juce::Font LookAndFeel::getPopupMenuFont() { return font (15.f); }
juce::Font LookAndFeel::getLabelFont (juce::Label& l)
{
    // texte d'une liste deroulante : meme taille que les autres controles (pas 70 % de la hauteur)
    if (auto* cb = dynamic_cast<juce::ComboBox*> (l.getParentComponent())) return getComboBoxFont (*cb);
    return font (juce::jlimit (9.f, 22.f, (float) l.getHeight() * 0.7f));
}

void LookAndFeel::drawLabel (juce::Graphics& g, juce::Label& l)
{
    g.fillAll (l.findColour (juce::Label::backgroundColourId));
    if (l.isBeingEdited()) return;
    g.setColour (l.findColour (juce::Label::textColourId).withMultipliedAlpha (l.isEnabled() ? 1.f : 0.5f));
    g.setFont (getLabelFont (l));
    const auto area = getLabelBorderSize (l).subtractedFrom (l.getLocalBounds());
    g.drawFittedText (lower (l.getText()), area, l.getJustificationType(),
                      juce::jmax (1, (int) ((float) area.getHeight() / g.getCurrentFont().getHeight())), l.getMinimumHorizontalScale());
}

void LookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool sep, bool active, bool hl,
                                     bool ticked, bool sub, const juce::String& t, const juce::String& sc,
                                     const juce::Drawable* icon, const juce::Colour* tc)
{
    LookAndFeel_V4::drawPopupMenuItem (g, area, sep, active, hl, ticked, sub, lower (t), sc, icon, tc);
}

void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    auto r = juce::Rectangle<float> ((float) w, (float) h);
    g.setColour (juce::Colour (0xff0e0e11));
    g.fillRoundedRectangle (r, 6.f);
    g.setColour (juce::Colour (0xff2e2e35));
    g.drawRoundedRectangle (r.reduced (0.5f), 6.f, 1.f);
    g.setColour (text);
    g.setFont (font (14.f));
    g.drawFittedText (lower (t), r.reduced (10.f, 6.f).toNearestInt(), juce::Justification::centredLeft, 4, 0.9f);
}

juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    const int w = juce::jmin (360, juce::roundToInt (juce::GlyphArrangement::getStringWidth (font (14.f), lower (tip))) + 24);
    const int lines = juce::jmax (1, (int) std::ceil (juce::GlyphArrangement::getStringWidth (font (14.f), lower (tip)) / 336.f));
    const int h = 14 + lines * 18;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
}

//==============================================================================
void FineSlider::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) { juce::Slider::mouseDown (e); return; }
    juce::PopupMenu m;
    m.addSectionHeader (getProperties()["title"].toString());
    m.addItem (1, u8 ("taper une valeur…"));
    m.addItem (2, u8 ("valeur par défaut (") + getTextFromValue (defaultValue) + ")", std::abs (getValue() - defaultValue) > 1.0e-9);
    if (extendMenu) { m.addSeparator(); extendMenu (m); }
    juce::Component::SafePointer<FineSlider> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 1) safe->enterValue();
        else if (r == 2) safe->setValue (safe->defaultValue, juce::sendNotificationSync);
        else if (r >= 100 && safe->onMenuResult) safe->onMenuResult (r);
    });
}

void FineSlider::enterValue()
{
    // saisie d'une valeur exacte (ravenn) : "1,5" ou "2.5k" acceptes
    auto* w = new juce::AlertWindow (getProperties()["title"].toString(), u8 ("valeur exacte :"), juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("v", getTextFromValue (getValue()));
    w->addButton ("ok", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("annuler", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<FineSlider> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
    {
        if (r != 1 || safe == nullptr) return;
        const double v = safe->getValueFromText (w->getTextEditorContents ("v"));
        safe->setValue (safe->snapValue (juce::jlimit (safe->getMinimum(), safe->getMaximum(), v), juce::Slider::notDragging), juce::sendNotificationSync);
    }), true);
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& t,
            const juce::String& tip, std::unique_ptr<FineSlider> custom)
    : owned (custom != nullptr ? std::move (custom) : std::make_unique<FineSlider>()),
      slider (*owned), paramId (id), title (t)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setTooltip (tip);
    slider.getProperties().set ("title", t);
    slider.setMouseDragSensitivity (220);
    slider.setPopupMenuEnabled (false);
    rep.c = this;
    slider.addListener (&rep);
    addAndMakeVisible (slider);
    setTooltip (tip);
    getProperties().set ("title", t);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    if (auto* prm = s.getParameter (id))
    {
        slider.defaultValue = prm->convertFrom0to1 (prm->getDefaultValue());
        slider.setDoubleClickReturnValue (true, slider.defaultValue);
    }
    setName (t);
}

void Knob::rebind (juce::AudioProcessorValueTreeState& s, const juce::String& id)
{
    if (id == paramId && att != nullptr) return;
    att.reset();
    paramId = id;
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    if (auto* prm = s.getParameter (id))
    {
        slider.defaultValue = prm->convertFrom0to1 (prm->getDefaultValue());
        slider.setDoubleClickReturnValue (true, slider.defaultValue);
    }
    repaint();
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (juce::jmax (24, getHeight() * 2 / 9) + (subText ? juce::jmax (10, getHeight() / 12) : 0));
    slider.setBounds (r);
}

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().removeFromBottom (juce::jmax (24, getHeight() * 2 / 9) + (subText ? juce::jmax (10, getHeight() / 12) : 0));
    const float lh = (float) juce::jmax (24, getHeight() * 2 / 9) * 0.5f;
    g.setColour (text.withAlpha (0.9f));
    g.setFont (font (juce::jlimit (8.f, 14.f, lh * 0.82f)));
    g.drawFittedText (lower (title), r.removeFromTop ((int) lh), juce::Justification::centredBottom, 1, 0.75f);
    g.setColour (slider.isMouseButtonDown() ? text : dim);   // la valeur s'allume pendant le reglage
    g.setFont (font (juce::jlimit (7.5f, 12.f, lh * 0.7f)));
    g.drawFittedText (lower (slider.getTextFromValue (slider.getValue())), r.removeFromTop ((int) lh), juce::Justification::centredTop, 1, 0.75f);
    if (subText)
    {
        g.setColour (accent.withAlpha (0.85f));
        g.setFont (font (juce::jlimit (7.5f, 12.f, lh * 0.66f)));
        g.drawFittedText (lower (subText()), r, juce::Justification::centredTop, 1, 0.75f);
    }
}

//==============================================================================
Segmented::Segmented (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& tip, juce::StringArray labels)
{
    auto* prm = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id));
    jassert (prm != nullptr);
    if (labels.isEmpty()) labels = prm->choices;
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (labels[i]));
        b->setColour (juce::TextButton::buttonOnColourId, accent);
        b->setTooltip (tip);
        b->getProperties().set ("title", prm->getName (40));
        b->onClick = [this, i] { attachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    attachment = std::make_unique<juce::ParameterAttachment> (*prm, [this] (float v)
    {
        const int idx = juce::roundToInt (v);
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setToggleState (i == idx, juce::dontSendNotification);
    }, s.undoManager);
    attachment->sendInitialUpdate();
}

void Segmented::resized()
{
    auto r = getLocalBounds();
    const int n = buttons.size();
    if (n == 0) return;
    const int w = (r.getWidth() - (n - 1)) / n;
    for (int i = 0; i < n; ++i)
        buttons[i]->setBounds (r.getX() + i * (w + 1), r.getY(), w, r.getHeight());
}

Pill::Pill (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& t, const juce::String& tip)
{
    button.setButtonText (t);
    button.setClickingTogglesState (true);
    button.setColour (juce::TextButton::buttonOnColourId, accent);
    button.setTooltip (tip);
    button.getProperties().set ("title", t);
    addAndMakeVisible (button);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, id, button);
}

//==============================================================================
void HelpLine::show (const juce::String& t, const juce::String& v, const juce::String& x)
{
    if (t == title && v == value && x == text) return;
    title = t; value = v; text = x;
    repaint();
}

void HelpLine::paint (juce::Graphics& g)
{
    using namespace juce;
    auto r = getLocalBounds().toFloat();
    auto a = r.reduced (4.f, 0.f);
    const float h = r.getHeight();
    if (title.isEmpty() && text.isEmpty())
    {
        g.setColour (dim);
        g.setFont (font (h * 0.38f));
        g.drawText (u8 ("survole un réglage pour voir à quoi il sert. clic droit sur un potard : valeur exacte et options."), a, Justification::centredLeft);
        return;
    }
    g.setFont (font (h * 0.4f));
    g.setColour (accent);
    const auto t = lower (title);
    const float tw = GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 12.f;
    g.drawText (t, a.removeFromLeft (tw), Justification::centredLeft);
    if (value.isNotEmpty())
    {
        g.setColour (venom::text);
        const auto v = lower (value);
        const float vw = GlyphArrangement::getStringWidth (g.getCurrentFont(), v) + 16.f;
        g.drawText (v, a.removeFromLeft (vw), Justification::centredLeft);
    }
    g.setColour (dim);
    g.setFont (font (h * 0.34f));
    g.drawFittedText (lower (text), a.toNearestInt(), Justification::centredLeft, 1, 0.6f);
}
}
