#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Charte VENOM de la suite, reprise de ravenn 2.8 (PluginEditor.h/.cpp, Views18.cpp, Views22.cpp)
// au detail pres : noir pur, panneaux 0b0b0d, un seul accent, police Aldine, textes en minuscules,
// potards VENOM (piste fine, arc d'accent, corps strie, point d'accent), pastilles arrondies,
// onglets discrets, ligne d'aide en bas. Aucun zoom au survol (regle de la suite, 7 dec. 2026).
namespace venom
{
    // ---- couleurs (ravenn ui::applyTheme, styles VENOM) : modifiees par setLook()
    inline juce::Colour bg     { 0xff000000 };
    inline juce::Colour panel  { 0xff0b0b0d };
    inline juce::Colour edge   { 0xff232328 };
    inline juce::Colour track  { 0xff1c1c22 };
    inline juce::Colour text   { 0xffecebef };
    inline juce::Colour dim    { 0xff8a8a94 };
    inline juce::Colour accent { 0xff8163ea };   // "violet" de ravenn (look raven)
    inline juce::Colour cyan   { 0xffb3a1f1 };   // accent eclairci (comme ravenn)
    inline juce::Colour green  { 0xff9a82ee };

    // les 12 looks VENOM de ravenn : raven, silver, blood, venom, abyss, ember, gold, ice, toxic, carnage, nebula, petrol
    constexpr int numLooks = 12;
    juce::Colour lookAccent (int i);
    const char* lookName (int i);
    void setLook (int i);                 // applique les couleurs (meme formule que ravenn)
    int currentLook();
    void loadLook();                      // look choisi sur cette machine (appearance.xml)
    void saveLook();
    void overrideColours (juce::Colour accentOverride, juce::Colour bgOverride, juce::Colour textOverride);   // skin du hub

    inline float uiScale = 1.f;           // echelle de la fenetre (posee par l'editeur)

    // minuscules partout, accents compris (É -> é, Œ -> œ), quel que soit le systeme
    juce::String lower (const juce::String& s);
    inline juce::String lower (const char* s) { return lower (juce::String::fromUTF8 (s)); }
    inline juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

    // police Aldine embarquee ; les petits textes un peu plus petits et un peu espaces (ravenn 2.4b)
    juce::Typeface::Ptr aldine();
    juce::Font font (float h, bool bold = false, float kerning = 0.f);

    void drawKnob (juce::Graphics&, juce::Rectangle<float> bounds, float pos, float zeroPos,
                   float startAngle, float endAngle, juce::Colour accent, float glow = 0.f);
    void drawPanel (juce::Graphics&, juce::Rectangle<float>, float s);
    void drawPanelTitle (juce::Graphics&, juce::Rectangle<float>, const juce::String& title, float s);
    void drawBackground (juce::Graphics&, juce::Rectangle<float> area, juce::Point<float> vanishing, float s);
    juce::Path rMark();                   // logo "(r)" de rush, commun a la suite

    //==========================================================================
    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel();
        void applyColours();
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider&) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool hover, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool hover, bool down) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        juce::Font getPopupMenuFont() override;
        juce::Font getLabelFont (juce::Label&) override;
        juce::Font getAlertWindowTitleFont() override { return font (17.f); }
        juce::Font getAlertWindowMessageFont() override { return font (15.f); }
        juce::Font getAlertWindowFont() override { return font (14.f); }
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        void drawLabel (juce::Graphics&, juce::Label&) override;
        void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                                bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                                const juce::Drawable* icon, const juce::Colour* textColour) override;
        void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
        juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override;
    };

    //==========================================================================
    // Potard precis (ravenn FineSlider) : glisser = regler ; Ctrl / Cmd / Shift + glisser = reglage fin ;
    // double-clic = valeur par defaut ; clic droit = menu (taper une valeur, valeur par defaut, options).
    class FineSlider : public juce::Slider
    {
    public:
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent& e) override
        {
            setMouseDragSensitivity (e.mods.isShiftDown() || e.mods.isCtrlDown() || e.mods.isCommandDown() ? 1600 : 220);
            juce::Slider::mouseDrag (e);
        }
        void enterValue();                                   // fenetre de saisie
        double defaultValue = 0.0;
        std::function<void (juce::PopupMenu&)> extendMenu;   // options propres au potard (ex. paliers du pitch)
        std::function<void (int)> onMenuResult;              // ids >= 100
    };

    // Potard VENOM (ravenn NeonKnob) : nom + valeur ecrits dessous, en minuscules.
    class Knob : public juce::Component, public juce::SettableTooltipClient
    {
        std::unique_ptr<FineSlider> owned;   // declare avant "slider" (ordre d'initialisation)
    public:
        Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& title,
              const juce::String& tip, std::unique_ptr<FineSlider> customSlider = nullptr);
        void resized() override;
        void paint (juce::Graphics&) override;
        FineSlider& slider;
        juce::String paramId;
        const juce::String title;
        void rebind (juce::AudioProcessorValueTreeState&, const juce::String& newParamId);   // meme potard, autre parametre
        std::function<juce::String()> subText;               // 3e ligne optionnelle (ex. nom de l'intervalle)
    private:
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
        struct Rep : juce::Slider::Listener { juce::Component* c = nullptr; void sliderValueChanged (juce::Slider*) override { if (c) c->repaint(); } } rep;
    };

    // boutons d'un parametre "choice", cote a cote (ravenn Segmented)
    class Segmented : public juce::Component
    {
    public:
        Segmented (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& tip, juce::StringArray labels = {});
        void resized() override;
        juce::OwnedArray<juce::TextButton> buttons;
    private:
        std::unique_ptr<juce::ParameterAttachment> attachment;
    };

    // pastille on / off liee a un parametre booleen (ravenn Pill)
    class Pill : public juce::Component
    {
    public:
        Pill (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& text, const juce::String& tip);
        void resized() override { button.setBounds (getLocalBounds()); }
        void rebind (juce::AudioProcessorValueTreeState& s, const juce::String& id)
        {
            att.reset();
            att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, id, button);
        }
        juce::TextButton button;
    private:
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
    };

    // ligne d'aide en bas de la fenetre (ravenn VhsInfo, style VENOM)
    class HelpLine : public juce::Component
    {
    public:
        void paint (juce::Graphics&) override;
        void show (const juce::String& title, const juce::String& value, const juce::String& text);
    private:
        juce::String title, value, text;
    };
}
