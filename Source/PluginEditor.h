#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <eco_skin/eco_skin.h>
#include "PluginProcessor.h"
#include "ui/Venom.h"

// Interface de vck 1.2.1 : charte VENOM de la suite (ravenn / venom / ddimensionss) :
// noir, un seul accent, police Aldine, textes en minuscules, potards VENOM sans zoom,
// barre du haut + menu « ⋯ », ligne d'aide, onglets en bas, fenetre redimensionnable.
namespace ui
{
    inline juce::Font font (float h, bool bold = false, float kerning = 0.f) { return venom::font (h, bold, kerning); }

    // Couleurs historiques de vck, ramenees a la charte : un seul accent et ses nuances.
    // Mises a jour par sync() quand le look ou la skin du hub change.
    inline juce::Colour bg, panel, edge, track, text, dim, violet, cyan, pink, red, amber, green, blue;
    inline void sync()
    {
        bg = venom::bg; panel = venom::panel; edge = venom::edge; track = venom::track;
        text = venom::text; dim = venom::dim;
        violet = venom::accent; cyan = venom::cyan; green = venom::green;
        pink = venom::accent.interpolatedWith (venom::text, 0.5f);
        blue = venom::accent.darker (0.35f);
        red = venom::text; amber = venom::text.interpolatedWith (venom::dim, 0.4f);
    }
}

//==============================================================================
class VckLookAndFeel : public venom::LookAndFeel
{
public:
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
};

//==============================================================================
// Champ numerique (BPM, transposition, GATE du clip) : glisser, double-clic = defaut
class ValueBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    ValueBox (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& title, const juce::String& tip);
    void resized() override { slider.setBounds (getLocalBounds()); }
    juce::String valueText() { return slider.getTextFromValue (slider.getValue()); }
    juce::Slider slider;
    const juce::String title;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// Boutons d'un parametre "choice", sur une ou plusieurs lignes
class Segmented : public juce::Component
{
public:
    Segmented (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::Colour c,
               const juce::String& tip, juce::StringArray labels = {});
    void resized() override;
    void setColumns (int c) { columns = c; resized(); }
    juce::OwnedArray<juce::TextButton> buttons;
private:
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int columns = 0;
};

class Pill : public juce::Component
{
public:
    Pill (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& text, const juce::String& tip);
    void resized() override { button.setBounds (getLocalBounds()); }
    juce::TextButton button;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
};

class ChoiceBox : public juce::Component
{
public:
    ChoiceBox (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& tip);
    void resized() override { box.setBounds (getLocalBounds()); }
    juce::ComboBox box;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> att;
};

using Knob = venom::Knob;

//==============================================================================
class VoiceView : public juce::Component, private juce::Timer
{
public:
    explicit VoiceView (VckProcessor& p);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    VckProcessor& proc;
    std::array<float, VckProcessor::maxBands> mod {}, out {}, peak {};
    float inL = 0.f, outL = 0.f, sib = 0.f;
};

class MidiRoll : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit MidiRoll (VckProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool dropHover = false;
    std::function<void()> onClick;
private:
    void timerCallback() override;
    VckProcessor& proc;
    vck::Clip clip;
    int version = -1;
};

// Graphe de hauteur (facon correcteur) : voix detectee et note du robot
class PitchGraph : public juce::Component, private juce::Timer
{
public:
    explicit PitchGraph (VckProcessor& p) : proc (p) { startTimerHz (30); setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { if (isShowing()) repaint(); }
    VckProcessor& proc;
    float centre = 60.f;
};

// Reponse du banc de filtres (bandes, plage, finesse) + niveau de chaque bande
class BankView : public juce::Component, private juce::Timer
{
public:
    explicit BankView (VckProcessor& p) : proc (p) { startTimerHz (25); setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { if (isShowing()) repaint(); }
    VckProcessor& proc;
};

// Page des presets : categories, recherche, tuiles ; renommer / supprimer les presets utilisateur
class PresetBrowser : public juce::Component
{
public:
    explicit PresetBrowser (VckProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void syncSelection();
    std::function<void()> onClose, onSave, onImport, onExport;
    std::function<void (const juce::String&)> onMessage;
private:
    void rebuildTiles();
    void userPresetMenu (const juce::String& name, juce::Component* target);
    VckProcessor& proc;
    juce::TextEditor search;
    juce::TextButton closeBtn, saveBtn { "save" }, importBtn { "import" }, folderBtn, exportBtn { "export" };
    juce::OwnedArray<juce::TextButton> catBtns, tiles;
    juce::Component tileHolder;
    juce::Viewport viewport;
    juce::String category { "TOUS" };
    juce::Rectangle<int> panel, tileArea;
};

// Fenetre « a propos » (menu ⋯) : version, formats, latence, raccourcis, liens
class AboutPanel : public juce::Component
{
public:
    explicit AboutPanel (VckProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override { if (onClose) onClose(); }
    std::function<void()> onClose;
private:
    VckProcessor& proc;
};

class ClipEditorPage;

//==============================================================================
class VckEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit VckEditor (VckProcessor&);
    ~VckEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void setPage (int page);
    void parentHierarchyChanged() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { roll.dropHover = dragHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { roll.dropHover = dragHover = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void paintOverChildren (juce::Graphics&) override;
    void showBrowser (bool show);
    void openClipEditor();
    void showAbout (bool show);
    void showMainMenu();
    void handleMenu (int result);   // action d'une entree du menu (testable sans souris)
    static constexpr int numMenuScales = 6;
    static constexpr float menuScales[numMenuScales] = { 0.70f, 0.75f, 0.85f, 1.00f, 1.25f, 1.50f };
    bool isHelpEnabled() const { return helpEnabled; }
    bool isAboutVisible() const { return about.isVisible(); }
    bool isBrowserVisible() const { return browser.isVisible(); }

    // ---- taille de la fenetre : base de dessin 1240 x 920, echelle 0,70 a 1,50 (ouverture : 0,75 = 930 x 690)
    static constexpr float baseW = 1240.f, baseH = 920.f;
    static constexpr float minScale = 0.70f, maxScale = 1.50f, defaultScale = 0.75f;
    static juce::Rectangle<int> sizeForScale (float scale);
    static juce::Rectangle<int> validSize (int width);   // largeur sauvee -> taille valide (sinon taille par defaut)
    void setScale (float scale);
    float currentScale() const { return (float) getWidth() / baseW; }

private:
    void timerCallback() override;
    void refreshPresets();
    void savePreset();
    void importPresets();
    void exportPreset();
    void importMidi();
    void showMessage (const juce::String& m);
    void buildBackground (float pxScale);
    void place (juce::Component& c, int page);
    void applyColours();
    void showHelpDefault();
    void setupSkin();
    static juce::File settingsFile();
    void loadSettings();
    void saveSettings();

    struct Panel { juce::String title; juce::Rectangle<int> area; int page; };

    VckProcessor& proc;
    VckLookAndFeel lnf;
    eco::Skin skin { "vck", "vck", JucePlugin_VersionString };

    // VOCODER
    Segmented bands;
    Knob loFreq, hiFreq, sharp, spread, inGain, gate, attack, release, formant, bright, character, sibil, breath;
    Pill freeze;
    BankView bankView;
    // CARRIER
    Segmented wave, mode, octave;
    Knob unison, detune, sub, noise, glide, vibrato, vibRate, velSens, envA, envR, bendRange;
    // AUTO
    Segmented key, voiceRange, harmony;
    ChoiceBox scale;
    Pill drone;
    Knob retune, humanize, tracking, hold, harmLevel, harmWidth, autoTrans;
    PitchGraph pitchGraph;
    // DOUBLER
    Segmented dblVoices;
    Pill dblLink;
    Knob dblMix, dblDirect, dblWidth, dblDetune, dblDelay, dblDrift, dblRate, dblHpf, dblLpf;
    juce::OwnedArray<Knob> dblVoiceKnobs;   // 4 voix x (delay, detune, pan, gain)
    // EFFECTS
    Knob drive, lowCut, highCut, comp, ensemble, ensRate, phaser, phRate, phDepth,
         delayMix, delayFb, delayTone, reverb, revSize, revPre, revDamp, revWidth;
    ChoiceBox delayTime;
    Pill pingPong;
    // OUTPUT (toujours visible)
    Segmented source;
    Knob robot, voice, width, output;
    // MIDI
    MidiRoll roll;
    juce::TextButton importMidiBtn, clearMidiBtn, editMidiBtn;
    Pill clipOn, loop;
    Segmented sync, rate;
    ValueBox bpm, transpose, clipGate;
    VoiceView voiceView;

    // barre du haut
    Pill noLatency, bypass;
    juce::TextButton undoBtn, redoBtn, resetBtn, prevBtn { "<" }, nextBtn { ">" }, saveBtn { "save" }, copyBtn, presetNameBtn, menuBtn;
    juce::OwnedArray<juce::TextButton> slotBtns, tabs;
    venom::HelpLine help;
    PresetBrowser browser;
    AboutPanel about;
    std::unique_ptr<ClipEditorPage> clipPage;
    std::unique_ptr<juce::FileChooser> chooser;

    std::vector<Panel> panels;
    std::vector<std::pair<juce::Component*, int>> pageOf;
    juce::Rectangle<int> tabArea, header, logoArea, infoArea, autoInfoArea, midiInfoArea, msgArea, statusArea, dblColsArea, carrierInfoArea, latArea;
    juce::Image background;
    juce::String shownPreset, message;
    int messageTicks = 0, page = 0, bgPage = -1, shownAB = -1, shownVoices = -1;
    bool shownBypass = false;
    float bgScale = 0.f;
    bool dragHover = false, helpEnabled = true, settingsLoaded = false, sizeReady = false;
    int defaultWidth = 0;   // taille choisie pour les nouvelles fenetres (reglage machine)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VckEditor)
};
