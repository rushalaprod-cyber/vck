#include "PluginEditor.h"
#ifndef JucePlugin_VersionString
 #define JucePlugin_VersionString "dev"
#endif
#include "UiDraw.h"
#include "ClipEditor.h"
using namespace uidraw;

namespace
{
    juce::String T (const char* s) { return juce::String::fromUTF8 (s); }
    enum Page { pgVocoder = 0, pgCarrier, pgAuto, pgDoubler, pgEffects, numPages };
    const char* tabNames[numPages] = { "vocoder", "carrier", "auto", "doubler", "effects" };
    constexpr int pgAlways = -1;
    const char* docUrl = "https://github.com/rushalaprod-cyber/vck#readme";
}

VckEditor::VckEditor (VckProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      // ---- VOCODER
      bands (p.apvts, "bands", ui::violet, T ("Nombre de bandes : peu = robot rétro, beaucoup = voix précise et intelligible. Le changement se fait en fondu, sans clic.")),
      loFreq (p.apvts, "loFreq", "LOW", T ("Fréquence de la bande la plus grave.")),
      hiFreq (p.apvts, "hiFreq", "HIGH", T ("Fréquence de la bande la plus aiguë.")),
      sharp (p.apvts, "sharp", "SHARP", T ("Finesse des bandes : bas = doux et fondu, haut = précis et métallique.")),
      spread (p.apvts, "spread", "SPREAD", T ("Bandes alternées gauche / droite : un robot en stéréo.")),
      inGain (p.apvts, "inGain", "INPUT", T ("Niveau de la voix qui entre dans vck (règle le gate et la détection).")),
      gate (p.apvts, "gate", "GATE", T ("Seuil du gate (avec hystérésis et maintien : il ne hache jamais la voix).")),
      attack (p.apvts, "attack", "ATTACK", T ("Vitesse de réaction du robot aux syllabes.")),
      release (p.apvts, "release", "RELEASE", T ("Durée de retombée : court = haché et robotique, long = lié et fluide.")),
      formant (p.apvts, "formant", "FORMANT", T ("Déplace les formants : + = voix plus petite, - = voix plus grosse, sans changer la note.")),
      bright (p.apvts, "bright", "BRIGHT", T ("Brillance : remonte les aigus de la voix pour plus d'intelligibilité.")),
      character (p.apvts, "character", "CHARACTER", T ("0 = intelligibilité maximale. Plus haut = on entend davantage le timbre de la porteuse (onde, synthé).")),
      sibil (p.apvts, "sibil", "CONSONNES", T ("Laisse passer les consonnes (s, ch, t, f) de ta voix.")),
      breath (p.apvts, "breath", "SOUFFLE", T ("Souffle ajouté à la porteuse sur les consonnes : des « s » naturels plutôt que buzzés.")),
      freeze (p.apvts, "freeze", "FREEZE", T ("Fige la voyelle en cours.")),
      bankView (p),
      // ---- CARRIER
      wave (p.apvts, "wave", ui::cyan, T ("SAW classique, SQUARE creux, PULSE nasal, SUPER large, BUZZ robot dur, NOISE chuchoté.")),
      mode (p.apvts, "mode", ui::cyan, T ("POLY = accords, MONO = une note (glide toujours), LEGATO = glide sur les notes liées (talkbox).")),
      octave (p.apvts, "octave", ui::cyan, T ("Octave de la porteuse.")),
      unison (p.apvts, "unison", "UNISON", T ("Oscillateurs par note : épaissit le son.")),
      detune (p.apvts, "detune", "DETUNE", T ("Écart entre les oscillateurs de l'unisson.")),
      sub (p.apvts, "sub", "SUB", T ("Oscillateur une octave en dessous : plus de corps.")),
      noise (p.apvts, "noise", "NOISE", T ("Souffle permanent dans la porteuse.")),
      glide (p.apvts, "glide", "GLIDE", T ("Glissement entre les notes.")),
      vibrato (p.apvts, "vibrato", "VIBRATO", T ("Vibrato naturel, qui arrive après l'attaque.")),
      vibRate (p.apvts, "vibRate", "VIB RATE", T ("Vitesse du vibrato.")),
      velSens (p.apvts, "velSens", "VELOCITY", T ("Sensibilité à la vélocité MIDI.")),
      envA (p.apvts, "envA", "ENV ATT", T ("Attaque des notes.")),
      envR (p.apvts, "envR", "ENV REL", T ("Relâchement des notes.")),
      bendRange (p.apvts, "bendRange", "BEND", T ("Amplitude du pitch bend (demi-tons).")),
      // ---- AUTO
      key (p.apvts, "key", ui::green, T ("Tonalité du morceau. Jamais changée par un preset.")),
      voiceRange (p.apvts, "voiceRange", ui::green, T ("Tessiture de ta voix : évite les erreurs d'octave. LARGE = tout.")),
      harmony (p.apvts, "harmony", ui::green, T ("Harmonies ajoutées automatiquement, dans la gamme.")),
      scale (p.apvts, "scale", T ("Gamme du morceau (jamais changée par un preset). LIBRE = suit ta voix exactement.")),
      drone (p.apvts, "drone", "DRONE", T ("Robot monotone : la porteuse reste sur la tonique, quelle que soit la note chantée.")),
      retune (p.apvts, "retune", "RETUNE", T ("Vitesse de correction : 0 = autotune dur, plus haut = plus naturel.")),
      humanize (p.apvts, "humanize", "HUMANIZE", T ("Garde une partie des nuances de ta voix (vibrato, attaques) autour de la note corrigée.")),
      tracking (p.apvts, "tracking", "TRACKING", T ("Sensibilité de la détection : bas = sûr (voix nette), haut = suit aussi les voix soufflées.")),
      hold (p.apvts, "hold", "HOLD", T ("Temps pendant lequel la note tient quand ta voix s'arrête ou devient une consonne.")),
      harmLevel (p.apvts, "harmLevel", "LEVEL", T ("Niveau des harmonies par rapport à la voix principale.")),
      harmWidth (p.apvts, "harmWidth", "WIDTH", T ("Largeur stéréo des harmonies : 0 = au centre, 100 % = écartées à gauche et à droite.")),
      autoTrans (p.apvts, "autoTrans", "TRANSP.", T ("Transpose le robot (demi-tons) par rapport à ta voix.")),
      pitchGraph (p),
      // ---- DOUBLER
      dblVoices (p.apvts, "dblVoices", ui::violet, T ("Doubleur façon Waves Doubler : 2 ou 4 voix.")),
      dblLink (p.apvts, "dblLink", "LINK", T ("LINK : quand tu tournes un réglage d'une voix, les autres voix suivent dans la même proportion (les écarts gauche / droite et + / - sont gardés).")),
      dblMix (p.apvts, "dblMix", "MIX", T ("Niveau des voix doublées.")),
      dblDirect (p.apvts, "dblDirect", "DIRECT", T ("Niveau du son direct (non doublé).")),
      dblWidth (p.apvts, "dblWidth", "WIDTH", T ("Largeur des voix doublées. Au-delà de 100 % : encore plus large (M/S).")),
      dblDetune (p.apvts, "dblDetune", "DETUNE x", T ("Multiplie le désaccord de toutes les voix.")),
      dblDelay (p.apvts, "dblDelay", "DELAY x", T ("Multiplie le retard de toutes les voix.")),
      dblDrift (p.apvts, "dblDrift", "DRIFT", T ("Dérive naturelle de hauteur et de placement (comme un vrai double).")),
      dblRate (p.apvts, "dblRate", "RATE", T ("Vitesse de la dérive.")),
      dblHpf (p.apvts, "dblHpf", "HPF", T ("Coupe-bas des voix doublées.")),
      dblLpf (p.apvts, "dblLpf", "LPF", T ("Coupe-haut des voix doublées.")),
      // ---- EFFECTS
      drive (p.apvts, "drive", "DRIVE", T ("Saturation à lampe, anti-repliement.")),
      lowCut (p.apvts, "lowCut", "LOW CUT", T ("Coupe-bas de sortie.")),
      highCut (p.apvts, "highCut", "HIGH CUT", T ("Coupe-haut de sortie.")),
      comp (p.apvts, "comp", "COMP", T ("Compresseur un bouton : resserre et densifie le robot.")),
      ensemble (p.apvts, "ensemble", "ENSEMBLE", T ("Chorus des string machines : le son vocoder des années 80.")),
      ensRate (p.apvts, "ensRate", "ENS RATE", T ("Vitesse de l'ensemble.")),
      phaser (p.apvts, "phaser", "PHASER", T ("Phaser 6 étages stéréo.")),
      phRate (p.apvts, "phRate", "PH RATE", T ("Vitesse du phaser.")),
      phDepth (p.apvts, "phDepth", "PH DEPTH", T ("Profondeur du phaser.")),
      delayMix (p.apvts, "delayMix", "MIX", T ("Délai calé sur le BPM.")),
      delayFb (p.apvts, "delayFb", "FEEDBACK", T ("Répétitions du délai.")),
      delayTone (p.apvts, "delayTone", "TONE", T ("Couleur des répétitions (plus sombre à gauche).")),
      reverb (p.apvts, "reverb", "MIX", T ("Réverbération.")),
      revSize (p.apvts, "revSize", "SIZE", T ("Taille de la pièce.")),
      revPre (p.apvts, "revPre", "PRE-DELAY", T ("Pré-délai : sépare la voix de la réverbe.")),
      revDamp (p.apvts, "revDamp", "DAMP", T ("Amortissement des aigus de la réverbe.")),
      revWidth (p.apvts, "revWidth", "WIDTH", T ("Largeur stéréo de la réverbe.")),
      delayTime (p.apvts, "delayTime", T ("Division du délai, calée sur le BPM.")),
      pingPong (p.apvts, "pingPong", "PING-PONG", T ("Répétitions alternées gauche / droite.")),
      // ---- OUTPUT
      source (p.apvts, "source", ui::cyan, T ("Ce qui joue les notes du robot. MIDI : clavier ou fichier .mid (sans note, vck suit ta voix tout seul). AUTO : suit ta voix. SIDECHAIN : un synthé externe."),
              juce::StringArray { "MIDI", "AUTO", "SIDECHAIN" }),
      robot (p.apvts, "robot", "ROBOT", T ("Niveau du robot (vocoder).")),
      voice (p.apvts, "voice", "VOIX", T ("Ta voix d'origine sous le robot (doublée si le doubleur est actif).")),
      width (p.apvts, "width", "WIDTH", T ("Largeur stéréo globale.")),
      output (p.apvts, "output", "OUTPUT", T ("Volume de sortie (limiteur transparent intégré).")),
      // ---- MIDI
      roll (p),
      clipOn (p.apvts, "clipOn", "PLAY", T ("Joue le clip MIDI importé.")),
      loop (p.apvts, "loop", "LOOP", T ("Boucle le clip MIDI.")),
      sync (p.apvts, "sync", ui::pink, T ("HOST : suit la lecture et le BPM du DAW. FREE : tourne au BPM réglé.")),
      rate (p.apvts, "rate", ui::pink, T ("Vitesse du clip : moitié, normale, double.")),
      bpm (p.apvts, "bpm", "bpm", T ("BPM en mode FREE (ou sans DAW). Glisse pour changer, double-clic = 120.")),
      transpose (p.apvts, "transpose", "transp.", T ("Transposition du clip MIDI en demi-tons.")),
      clipGate (p.apvts, "clipGate", "gate", T ("GATE : longueur jouée de chaque note du clip. 100 % = comme écrite, moins = plus piqué, plus = plus lié.")),
      voiceView (p),
      noLatency (p.apvts, "noLatency", "NO LATENCY", T ("Coupé : mode HQ (17 ms compensés par le DAW) — la hauteur est détectée en avance et le limiteur anticipe. Allumé : zéro latence pour chanter en direct.")),
      bypass (p.apvts, "bypass", "BYPASS", T ("Écoute le son d'origine (aligné sur la latence).")),
      browser (p),
      about (p)
{
    venom::loadLook();
    setLookAndFeel (&lnf);
    loadSettings();

    key.setColumns (12);
    dblVoices.setColumns (1);
    source.setColumns (1);

    // 4 voix du doubleur : retard, desaccord, panoramique, gain
    for (int i = 0; i < 4; ++i)
    {
        const juce::String n (i + 1);
        dblVoiceKnobs.add (new Knob (p.apvts, "dblDelay" + n, "delay", T ("Retard de cette voix.")));
        dblVoiceKnobs.add (new Knob (p.apvts, "dblDetune" + n, "detune", T ("Désaccord de cette voix (cents, + ou -).")));
        dblVoiceKnobs.add (new Knob (p.apvts, "dblPan" + n, "pan", T ("Placement de cette voix.")));
        dblVoiceKnobs.add (new Knob (p.apvts, "dblGain" + n, "gain", T ("Niveau de cette voix.")));
    }

    // ---- placement par page (pgAlways = toujours visible)
    for (juce::Component* c : std::initializer_list<juce::Component*> { &bands, &loFreq, &hiFreq, &sharp, &spread, &inGain, &gate, &attack, &release,
                                                                         &formant, &bright, &character, &sibil, &breath, &freeze, &bankView })
        place (*c, pgVocoder);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &wave, &mode, &octave, &unison, &detune, &sub, &noise, &glide, &vibrato,
                                                                         &vibRate, &velSens, &envA, &envR, &bendRange })
        place (*c, pgCarrier);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &key, &voiceRange, &harmony, &scale, &drone, &retune, &humanize, &tracking,
                                                                         &hold, &harmLevel, &harmWidth, &autoTrans, &pitchGraph })
        place (*c, pgAuto);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &dblVoices, &dblLink, &dblMix, &dblDirect, &dblWidth, &dblDetune, &dblDelay, &dblDrift,
                                                                         &dblRate, &dblHpf, &dblLpf })
        place (*c, pgDoubler);
    for (auto* k : dblVoiceKnobs) place (*k, pgDoubler);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &drive, &lowCut, &highCut, &comp, &ensemble, &ensRate, &phaser, &phRate, &phDepth,
                                                                         &delayMix, &delayFb, &delayTone, &delayTime, &pingPong, &reverb, &revSize,
                                                                         &revPre, &revDamp, &revWidth })
        place (*c, pgEffects);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &source, &robot, &voice, &width, &output, &roll, &importMidiBtn, &clearMidiBtn, &editMidiBtn, &clipGate,
                                                                         &clipOn, &loop, &sync, &rate, &bpm, &transpose, &voiceView,
                                                                         &noLatency, &bypass, &undoBtn, &redoBtn, &resetBtn, &prevBtn, &nextBtn,
                                                                         &saveBtn, &copyBtn, &presetNameBtn, &menuBtn, &help })
        addAndMakeVisible (c);

    // ---- MIDI
    importMidiBtn.setButtonText ("import midi");
    clearMidiBtn.setButtonText ("clear");
    importMidiBtn.setTooltip (T ("Charge un fichier .mid : la mélodie / les accords joueront le robot, calés sur le tempo."));
    clearMidiBtn.setTooltip (T ("Retire le clip MIDI."));
    importMidiBtn.onClick = [this] { importMidi(); };
    editMidiBtn.setButtonText ("edit");
    editMidiBtn.setTooltip (T ("Ouvre le piano roll : écris, déplace, allonge les notes, change la longueur de la boucle. Tout reste calé sur le BPM."));
    editMidiBtn.onClick = [this] { openClipEditor(); };
    roll.onClick = [this] { openClipEditor(); };
    roll.setTooltip (T ("Clic : ouvre le piano roll. Glisse un .mid ici pour l'importer."));
    roll.getProperties().set ("title", "clip midi");
    clearMidiBtn.onClick = [this] { proc.clearMidi(); };

    // ---- barre du haut (positions de ravenn)
    undoBtn.getProperties().set ("icon", "undo");
    undoBtn.setTooltip (T ("Annuler le dernier réglage."));
    undoBtn.getProperties().set ("title", "undo");
    undoBtn.onClick = [this] { proc.undo.undo(); };
    redoBtn.getProperties().set ("icon", "redo");
    redoBtn.setTooltip (T ("Rétablir le réglage annulé."));
    redoBtn.getProperties().set ("title", "redo");
    redoBtn.onClick = [this] { proc.undo.redo(); };
    resetBtn.setButtonText ("reset");
    resetBtn.setTooltip (T ("Remet tous les paramètres par défaut (la gamme reste). Annulable avec undo."));
    resetBtn.onClick = [this] { proc.resetAllParameters(); };
    prevBtn.setTooltip (T ("Preset précédent."));
    nextBtn.setTooltip (T ("Preset suivant."));
    prevBtn.onClick = [this] { proc.presets.previous(); };
    nextBtn.onClick = [this] { proc.presets.next(); };
    saveBtn.setTooltip (T ("Sauve le réglage actuel comme preset utilisateur."));
    saveBtn.onClick = [this] { savePreset(); };
    presetNameBtn.setTooltip (T ("Ouvre la page des presets (catégories, recherche, import / export)."));
    presetNameBtn.getProperties().set ("title", "preset");
    presetNameBtn.onClick = [this] { if (clipPage != nullptr) clipPage->setVisible (false); showAbout (false); showBrowser (! browser.isVisible()); };
    menuBtn.setButtonText (T ("⋯"));
    menuBtn.setTooltip (T ("Menu : presets, taille de la fenêtre, look, aide, documentation, à propos."));
    menuBtn.getProperties().set ("title", "menu");
    menuBtn.onClick = [this] { showMainMenu(); };
    for (int i = 0; i < 4; ++i)
    {
        auto* b = slotBtns.add (new juce::TextButton (juce::String::charToString ((juce::juce_wchar) ('a' + i))));
        b->setTooltip (T ("Slots de comparaison A / B / C / D : chaque slot garde ses propres réglages (sauvés avec le projet)."));
        b->getProperties().set ("title", "slot " + juce::String::charToString ((juce::juce_wchar) ('a' + i)));
        b->onClick = [this, i] { proc.selectSlot (i); };
        addAndMakeVisible (b);
    }
    copyBtn.setButtonText (T ("→"));
    copyBtn.setTooltip (T ("Copie les réglages actuels dans un autre slot."));
    copyBtn.getProperties().set ("title", "copier le slot");
    copyBtn.onClick = [this]
    {
        const int cur = proc.getABSlot();
        juce::PopupMenu m;
        m.addSectionHeader (T ("copier ") + juce::String::charToString ((juce::juce_wchar) ('a' + cur)) + T (" vers…"));
        for (int i = 0; i < 4; ++i)
            if (i != cur) m.addItem (i + 1, juce::String::charToString ((juce::juce_wchar) ('a' + i)) + (proc.slotHasState (i) ? T ("  (remplace)") : juce::String()));
        m.addSeparator();
        m.addItem (10, T ("tous les autres slots"));
        juce::Component::SafePointer<VckEditor> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&copyBtn), [safe, cur] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 10) { for (int i = 0; i < 4; ++i) if (i != cur) safe->proc.copySlotTo (i); }
            else safe->proc.copySlotTo (r - 1);
        });
    };

    // ---- onglets (en bas, comme ravenn)
    for (int i = 0; i < numPages; ++i)
    {
        auto* t = tabs.add (new juce::TextButton (tabNames[i]));
        t->getProperties().set ("tab", true);
        t->onClick = [this, i] { setPage (i); };
        addAndMakeVisible (t);
    }

    // ---- piano roll
    clipPage = std::make_unique<ClipEditorPage> (p);
    addChildComponent (*clipPage);
    clipPage->onClose = [this] { clipPage->setVisible (false); };
    clipPage->onImport = [this] { importMidi(); };

    // ---- page des presets
    addChildComponent (browser);
    browser.onClose = [this] { browser.setVisible (false); };
    browser.onSave = [this] { savePreset(); };
    browser.onImport = [this] { importPresets(); };
    browser.onExport = [this] { exportPreset(); };
    browser.onMessage = [this] (const juce::String& m) { refreshPresets(); showMessage (m); };

    // ---- a propos
    addChildComponent (about);
    about.onClose = [this] { showAbout (false); };

    // aide au survol : l'editeur ecoute la souris de tous ses enfants
    addMouseListener (this, true);

    setupSkin();

    // ---- taille : celle du projet, sinon celle du hub, sinon celle choisie sur cette machine, sinon 75 %
    // (lue avant setResizeLimits : celui-ci redimensionne deja la fenetre vide, ce qui ecraserait la taille du projet)
    int w = proc.editorWidth.load();
    if (w <= 0) w = skin.windowSize (0, 0).getWidth();
    if (w <= 0) w = defaultWidth;
    const auto sz = validSize (w);
    setResizable (true, true);
    const auto mn = sizeForScale (minScale), mx = sizeForScale (maxScale);
    setResizeLimits (mn.getWidth(), mn.getHeight(), mx.getWidth(), mx.getHeight());
    getConstrainer()->setFixedAspectRatio ((double) baseW / (double) baseH);
    setSize (sz.getWidth(), sz.getHeight());
    sizeReady = true;

    applyColours();
    setPage (pgVocoder);
    refreshPresets();
    showHelpDefault();
    startTimerHz (15);
}

VckEditor::~VckEditor()
{
    stopTimer();
    removeMouseListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
// Taille de la fenetre
juce::Rectangle<int> VckEditor::sizeForScale (float scale)
{
    scale = juce::jlimit (minScale, maxScale, scale);
    return { juce::roundToInt (baseW * scale), juce::roundToInt (baseH * scale) };
}

juce::Rectangle<int> VckEditor::validSize (int width)
{
    // largeur inconnue ou hors limites (ancienne version, fichier abime) -> taille par defaut
    float scale = width > 0 ? (float) width / baseW : defaultScale;
    if (! std::isfinite (scale) || scale < minScale - 0.001f || scale > maxScale + 0.001f) scale = defaultScale;
    // jamais plus grand que l'ecran principal (marge pour la barre du DAW)
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto area = d->userArea;
        if (area.getWidth() > 0 && area.getHeight() > 0)
        {
            const float fit = juce::jmin ((float) area.getWidth() * 0.95f / baseW, (float) area.getHeight() * 0.85f / baseH);
            scale = juce::jmax (minScale, juce::jmin (scale, fit));
        }
    }
    return sizeForScale (scale);
}

void VckEditor::setScale (float scale)
{
    const auto r = sizeForScale (scale);
    setSize (r.getWidth(), r.getHeight());
}

juce::File VckEditor::settingsFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("vck").getChildFile ("settings.xml");
}

void VckEditor::loadSettings()
{
    if (auto xml = juce::XmlDocument::parse (settingsFile()))
    {
        defaultWidth = xml->getIntAttribute ("windowWidth", 0);
        helpEnabled = xml->getBoolAttribute ("help", true);
    }
    settingsLoaded = true;
}

void VckEditor::saveSettings()
{
    juce::XmlElement xml ("VCKSETTINGS");
    xml.setAttribute ("windowWidth", defaultWidth);
    xml.setAttribute ("help", helpEnabled);
    settingsFile().getParentDirectory().createDirectory();
    xml.writeTo (settingsFile());
}

//==============================================================================
void VckEditor::setupSkin()
{
    using venom::u8;
    skin.addColour ("accent", "Accent", venom::accent);
    skin.addColour ("background", "Fond", venom::bg);
    skin.addColour ("text", "Texte", venom::text);
    skin.addFont ("main", "Police");

    const juce::String hdr = u8 ("En-tête");
    skin.registerControl (undoBtn, "header.undo", "Undo", hdr);
    skin.registerControl (redoBtn, "header.redo", "Redo", hdr);
    skin.registerControl (resetBtn, "header.reset", {}, hdr);
    skin.registerControl (prevBtn, "header.prev", u8 ("Preset précédent"), hdr);
    skin.registerControl (presetNameBtn, "header.preset", "Preset", hdr);
    skin.registerControl (nextBtn, "header.next", "Preset suivant", hdr);
    skin.registerControl (saveBtn, "header.save", {}, hdr);
    skin.registerControl (noLatency, "header.noLatency", "No latency", hdr);
    skin.registerControl (bypass, "header.bypass", "Bypass", hdr);
    skin.registerControl (copyBtn, "header.copy", "Copier le slot", hdr);
    skin.registerControl (menuBtn, "header.menu", "Menu", hdr, eco::canMove);
    for (int i = 0; i < slotBtns.size(); ++i)
        skin.registerControl (*slotBtns[i], "header.slot" + juce::String (i), "Slot " + juce::String::charToString ((juce::juce_wchar) ('A' + i)), hdr);

    skin.registerControl (voiceView, "view.voice", "Vue de la voix", "Affichage", eco::canMove | eco::canHide);
    skin.registerControl (roll, "view.midi", "Clip MIDI", "Affichage", eco::canMove | eco::canHide);
    skin.registerControl (help, "footer.help", "Ligne d'aide", "Pied", eco::canMove | eco::canHide);
    skin.registerControl (importMidiBtn, "midi.import", {}, "MIDI");
    skin.registerControl (editMidiBtn, "midi.edit", {}, "MIDI");
    skin.registerControl (clearMidiBtn, "midi.clear", {}, "MIDI");

    // chaque controle : id p<page>.<parametre> (ou io.<parametre> pour ceux qui restent visibles)
    auto idOf = [] (juce::Component* c) -> juce::String
    {
        if (auto* k = dynamic_cast<Knob*> (c)) return k->paramId;
        return c->getComponentID();
    };
    const std::pair<juce::Component*, const char*> ids[] = {
        { &bands, "bands" }, { &freeze, "freeze" }, { &bankView, "bankView" }, { &wave, "wave" }, { &mode, "mode" }, { &octave, "octave" },
        { &key, "key" }, { &voiceRange, "voiceRange" }, { &harmony, "harmony" }, { &scale, "scale" }, { &drone, "drone" }, { &pitchGraph, "pitchGraph" },
        { &dblVoices, "dblVoices" }, { &dblLink, "dblLink" }, { &delayTime, "delayTime" }, { &pingPong, "pingPong" },
        { &source, "source" }, { &clipOn, "clipOn" }, { &loop, "loop" }, { &sync, "sync" }, { &rate, "rate" }, { &bpm, "bpm" },
        { &transpose, "transpose" }, { &clipGate, "clipGate" } };
    for (auto& [c, id] : ids) c->setComponentID (id);

    std::vector<std::pair<juce::Component*, int>> all (pageOf.begin(), pageOf.end());
    for (juce::Component* c : std::initializer_list<juce::Component*> { &source, &robot, &voice, &width, &output, &clipOn, &loop, &sync, &rate, &bpm, &transpose, &clipGate })
        all.push_back ({ c, pgAlways });
    for (auto& [c, pg] : all)
    {
        const auto pid = idOf (c);
        if (pid.isEmpty()) continue;
        juce::String label = c->getProperties()["title"].toString();
        if (auto* k = dynamic_cast<Knob*> (c)) label = k->title;
        if (auto* v = dynamic_cast<ValueBox*> (c)) label = v->title;
        if (auto* pl = dynamic_cast<Pill*> (c)) label = pl->button.getButtonText();
        if (label.isEmpty())
            if (auto* prm = proc.apvts.getParameter (pid)) label = prm->getName (40);
        if (label.isEmpty()) label = pid;
        const bool isView = pid == "bankView" || pid == "pitchGraph";
        const auto group = pg < 0 ? (pid.startsWith ("clip") || pid == "loop" || pid == "sync" || pid == "rate" || pid == "bpm" || pid == "transpose"
                                        ? juce::String ("MIDI") : juce::String ("Sortie"))
                                  : juce::String (tabNames[pg]).toUpperCase();
        const auto key = (pg < 0 ? juce::String ("io") : "p" + juce::String (pg)) + "." + pid;
        // les vues et les potards se deplacent / se masquent ; on ne renomme que les boutons
        skin.registerControl (*c, key, label, group, isView || dynamic_cast<Knob*> (c) != nullptr ? (eco::canMove | eco::canHide) : eco::allFlags);
    }
    skin.onChange = [this] { applyColours(); };
    skin.attach (*this);
}

void VckEditor::applyColours()
{
    venom::setLook (venom::currentLook());
    venom::overrideColours (skin.hasColour ("accent") ? skin.colour ("accent") : juce::Colour(),
                            skin.hasColour ("background") ? skin.colour ("background") : juce::Colour(),
                            skin.hasColour ("text") ? skin.colour ("text") : juce::Colour());
    ui::sync();
    lnf.applyColours();
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
    {
        if (auto* s = dynamic_cast<juce::Slider*> (&c)) s->setColour (juce::Slider::rotarySliderFillColourId, venom::accent);
        if (auto* b = dynamic_cast<juce::TextButton*> (&c)) b->setColour (juce::TextButton::buttonOnColourId, venom::accent);
        for (auto* ch : c.getChildren()) walk (*ch);
    };
    walk (*this);
    background = {};
    repaint();
}

//==============================================================================
// Menu « ⋯ » : chaque entree fait vraiment quelque chose
void VckEditor::showMainMenu()
{
    using venom::u8;
    juce::PopupMenu m, sizeMenu, lookMenu;
    const float cur = currentScale();
    for (int i = 0; i < numMenuScales; ++i)
    {
        const auto r = sizeForScale (menuScales[i]);
        sizeMenu.addItem (100 + i, juce::String (juce::roundToInt (menuScales[i] * 100.f)) + " %   (" + juce::String (r.getWidth()) + " x " + juce::String (r.getHeight()) + ")"
                                       + (i == 1 ? u8 ("  · défaut") : juce::String()),
                          true, std::abs (cur - menuScales[i]) < 0.01f);
    }
    sizeMenu.addSeparator();
    sizeMenu.addItem (110, u8 ("ouvrir les nouvelles fenêtres à cette taille"), true,
                      defaultWidth > 0 && std::abs (defaultWidth - getWidth()) <= 2);
    sizeMenu.addItem (111, u8 ("revenir à la taille par défaut (75 %)"));
    for (int i = 0; i < venom::numLooks; ++i) lookMenu.addItem (200 + i, venom::lookName (i), true, i == venom::currentLook());

    m.addSectionHeader (juce::String ("vck ") + JucePlugin_VersionString);
    m.addItem (1, u8 ("presets…"));
    m.addItem (2, u8 ("sauver le preset…"));
    m.addItem (3, u8 ("importer des presets…"));
    m.addItem (4, u8 ("exporter le preset…"));
    m.addItem (5, u8 ("ouvrir le dossier des presets"));
    m.addSeparator();
    m.addSubMenu (u8 ("taille de la fenêtre"), sizeMenu);
    m.addSubMenu ("look", lookMenu);
    m.addItem (6, u8 ("aide au survol (ligne du bas)"), true, helpEnabled);
    m.addSeparator();
    m.addItem (7, u8 ("documentation (navigateur)"));
    m.addItem (8, u8 ("à propos de vck"));

    juce::Component::SafePointer<VckEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuBtn), [safe] (int r)
    {
        if (safe != nullptr && r != 0) safe->handleMenu (r);
    });
}

void VckEditor::handleMenu (int r)
{
    switch (r)
    {
        case 1: if (clipPage != nullptr) clipPage->setVisible (false); showAbout (false); showBrowser (true); return;
        case 2: savePreset(); return;
        case 3: importPresets(); return;
        case 4: exportPreset(); return;
        case 5: proc.presets.openFolder(); return;
        case 6:
            helpEnabled = ! helpEnabled;
            saveSettings();
            showHelpDefault();
            return;
        case 7:
            if (! juce::URL (docUrl).launchInDefaultBrowser())
                showMessage (T ("impossible d'ouvrir le navigateur : ") + docUrl);
            return;
        case 8: showBrowser (false); if (clipPage != nullptr) clipPage->setVisible (false); showAbout (true); return;
        case 110:
            defaultWidth = getWidth();
            saveSettings();
            showMessage (T ("les nouvelles fenêtres de vck s'ouvriront à cette taille"));
            return;
        case 111:
            defaultWidth = 0;
            saveSettings();
            setScale (defaultScale);
            return;
        default: break;
    }
    if (r >= 100 && r < 100 + numMenuScales) { setScale (menuScales[r - 100]); return; }
    if (r >= 200 && r < 200 + venom::numLooks)
    {
        venom::setLook (r - 200);
        venom::saveLook();
        applyColours();
    }
}

void VckEditor::showAbout (bool show)
{
    about.setVisible (show);
    if (show) about.toFront (false);
}

void VckEditor::showBrowser (bool show)
{
    if (show) browser.refresh();
    browser.setVisible (show);
    if (show) browser.toFront (false);
}

void VckEditor::openClipEditor()
{
    browser.setVisible (false);
    showAbout (false);
    clipPage->open();
}

void VckEditor::place (juce::Component& c, int pg)
{
    pageOf.push_back ({ &c, pg });
    addChildComponent (c);
}

void VckEditor::setPage (int pg)
{
    page = juce::jlimit (0, numPages - 1, pg);
    for (auto& [c, p] : pageOf) c->setVisible (p == page);
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState (i == page, juce::dontSendNotification);
    shownVoices = -1;
    browser.toFront (false);
    if (clipPage != nullptr) clipPage->toFront (false);
    about.toFront (false);
    skin.applyLayout();   // le hub ne liste que les controles de la page ouverte
    repaint();
}

void VckEditor::parentHierarchyChanged()
{
    AudioProcessorEditor::parentHierarchyChanged();
}

void VckEditor::refreshPresets()
{
    shownPreset = proc.presets.getCurrent();
    presetNameBtn.setButtonText (shownPreset + T ("  ▾"));
    browser.refresh();
}

void VckEditor::savePreset()
{
    auto* w = new juce::AlertWindow (T ("sauver le preset"), T ("nom du preset :"), juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.presets.isFactory (proc.presets.getCurrent()) ? juce::String() : proc.presets.getCurrent());
    w->addButton ("ok", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("annuler", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<VckEditor> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result != 1 || safe == nullptr) return;
        if (safe->proc.presets.save (w->getTextEditorContents ("name"))) { safe->refreshPresets(); safe->showMessage (T ("preset sauvé")); }
        else safe->showMessage (T ("nom invalide (ou nom d'un preset d'usine)"));
    }), true);
}

void VckEditor::importPresets()
{
    chooser = std::make_unique<juce::FileChooser> (T ("importer des presets vck"), juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.preset");
    juce::Component::SafePointer<VckEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        const int n = safe->proc.presets.importFiles (fc.getResults());
        if (n > 0) { safe->refreshPresets(); safe->showMessage (juce::String (n) + T (" preset(s) importé(s)")); }
    });
}

void VckEditor::exportPreset()
{
    chooser = std::make_unique<juce::FileChooser> (T ("exporter le preset"),
                  juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (proc.presets.getCurrent() + ".preset"), "*.preset");
    juce::Component::SafePointer<VckEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        auto f = fc.getResult();
        if (f == juce::File()) return;
        if (auto xml = safe->proc.apvts.copyState().createXml())
            safe->showMessage (xml->writeTo (f.withFileExtension (".preset")) ? T ("preset exporté : ") + f.getFileNameWithoutExtension()
                                                                               : T ("impossible d'écrire ") + f.getFullPathName());
    });
}

void VckEditor::importMidi()
{
    chooser = std::make_unique<juce::FileChooser> (T ("choisis un fichier MIDI"), juce::File(), "*.mid;*.midi");
    juce::Component::SafePointer<VckEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
    {
        if (safe == nullptr) return;
        auto f = fc.getResult();
        if (f.existsAsFile()) safe->filesDropped ({ f.getFullPathName() }, 0, 0);
    });
}

bool VckEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi") || f.endsWithIgnoreCase (".preset")) return true;
    return false;
}

void VckEditor::filesDropped (const juce::StringArray& files, int, int)
{
    roll.dropHover = dragHover = false;
    juce::Array<juce::File> presetFiles;
    for (auto& path : files)
    {
        if (path.endsWithIgnoreCase (".preset")) { presetFiles.add (juce::File (path)); continue; }
        if (! (path.endsWithIgnoreCase (".mid") || path.endsWithIgnoreCase (".midi"))) continue;
        juce::String err;
        if (proc.loadMidi (juce::File (path), err))
        {
            // importer un MIDI = vouloir l'entendre : source MIDI + lecture (une etape d'undo)
            proc.undo.beginNewTransaction ("MIDI");
            proc.presets.setTreeValue ("source", 0.f, &proc.undo);
            proc.presets.setTreeValue ("clipOn", 1.f, &proc.undo);
            proc.undo.beginNewTransaction();
            showMessage (T ("midi chargé : ") + juce::File (path).getFileNameWithoutExtension() + T ("  ·  calé sur le tempo"));
        }
        else showMessage (err);
    }
    if (! presetFiles.isEmpty() && proc.presets.importFiles (presetFiles) > 0) { refreshPresets(); showMessage (T ("preset(s) importé(s)")); }
    repaint();
}

void VckEditor::showMessage (const juce::String& m) { message = m; messageTicks = 15 * 4; repaint(); }

//==============================================================================
// Ligne d'aide : ce que fait le controle survole (sinon le preset en cours)
void VckEditor::showHelpDefault()
{
    if (! helpEnabled) { help.show ({}, {}, T ("aide au survol coupée (menu ⋯ pour la remettre)")); return; }
    help.show ("preset", proc.presets.getCurrent(), proc.presets.getInfo (proc.presets.getCurrent()));
}

void VckEditor::mouseMove (const juce::MouseEvent& e)
{
    if (! helpEnabled) return;
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
    {
        if (auto* k = dynamic_cast<Knob*> (c))
        {
            help.show (k->title, k->slider.getTextFromValue (k->slider.getValue()), k->slider.getTooltip());
            return;
        }
        if (auto* v = dynamic_cast<ValueBox*> (c))
        {
            help.show (v->title, v->valueText(), v->getTooltip());
            return;
        }
        if (auto* tc = dynamic_cast<juce::SettableTooltipClient*> (c))
        {
            const auto tip = tc->getTooltip();
            if (tip.isEmpty()) continue;
            juce::String title = c->getProperties()["title"].toString();
            if (title.isEmpty())
                if (auto* b = dynamic_cast<juce::Button*> (c)) title = b->getButtonText();
            help.show (title, {}, tip);
            return;
        }
    }
    showHelpDefault();
}

void VckEditor::mouseExit (const juce::MouseEvent& e)
{
    if (e.eventComponent == this) showHelpDefault();
}

void VckEditor::timerCallback()
{
    if (proc.presets.getCurrent() != shownPreset)
    {
        shownPreset = proc.presets.getCurrent();
        presetNameBtn.setButtonText (shownPreset + T ("  ▾"));
        browser.syncSelection();
        if (! isMouseOverOrDragging (true)) showHelpDefault();
    }
    const int slot = proc.getABSlot();
    for (int i = 0; i < slotBtns.size(); ++i)
    {
        slotBtns[i]->setToggleState (i == slot, juce::dontSendNotification);
        slotBtns[i]->setAlpha (proc.slotHasState (i) ? 1.f : 0.5f);
    }
    // une etape d'undo par geste (rien tant que la souris est enfoncee)
    if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) proc.undo.beginNewTransaction();
    undoBtn.setEnabled (proc.undo.canUndo());
    redoBtn.setEnabled (proc.undo.canRedo());

    // valeur en direct dans l'aide pendant un reglage
    if (helpEnabled)
        for (auto& [c, pg] : pageOf)
            if (auto* k = dynamic_cast<Knob*> (c))
                if (k->slider.isMouseButtonDown()) help.show (k->title, k->slider.getTextFromValue (k->slider.getValue()), k->slider.getTooltip());
    if (helpEnabled)
        for (auto* k : { &robot, &voice, &width, &output })
            if (k->slider.isMouseButtonDown()) help.show (k->title, k->slider.getTextFromValue (k->slider.getValue()), k->slider.getTooltip());

    // doubleur : voix 3 et 4 estompees en mode 2 voix
    const int dv = (int) proc.apvts.getRawParameterValue ("dblVoices")->load();
    if (dv != shownVoices)
    {
        shownVoices = dv;
        for (int i = 0; i < dblVoiceKnobs.size(); ++i)
        {
            const int voiceIdx = i / 4;
            const bool on = dv == 2 || (dv == 1 && voiceIdx < 2);
            dblVoiceKnobs[i]->setAlpha (on ? 1.f : 0.35f);
        }
        if (page == pgDoubler) repaint (dblColsArea);
    }
    const bool byp = proc.apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    if (byp != shownBypass) { shownBypass = byp; repaint(); }
    if (messageTicks > 0 && --messageTicks == 0) repaint (msgArea);
    repaint (statusArea);
    repaint (midiInfoArea);
    repaint (latArea);
    if (page == pgAuto) repaint (autoInfoArea);
}

//==============================================================================
void VckEditor::buildBackground (float pxScale)
{
    using namespace juce;
    const int w = jmax (1, getWidth()), h = jmax (1, getHeight());
    background = Image (Image::ARGB, jmax (1, roundToInt ((float) w * pxScale)), jmax (1, roundToInt ((float) h * pxScale)), true);
    bgScale = pxScale;
    bgPage = page;
    Graphics g (background);
    g.addTransform (AffineTransform::scale (pxScale));
    const float s = (float) w / baseW;
    venom::drawBackground (g, Rectangle<float> (0, 0, (float) w, (float) h), { (float) w * 0.4f, (float) h * 0.42f }, s);
    for (auto& pnl : panels)
    {
        if (pnl.page != pgAlways && pnl.page != page) continue;
        venom::drawPanel (g, pnl.area.toFloat(), s);
        venom::drawPanelTitle (g, pnl.area.toFloat(), pnl.title, s);
    }
}

void VckEditor::paint (juce::Graphics& g)
{
    using namespace juce;
    const float s = (float) getWidth() / baseW;
    const float pxs = jlimit (1.f, 4.f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (background.isNull() || bgPage != page || bgScale != pxs
        || background.getWidth() != roundToInt ((float) getWidth() * pxs) || background.getHeight() != roundToInt ((float) getHeight() * pxs))
        buildBackground (pxs);
    g.drawImage (background, getLocalBounds().toFloat());

    // ---- barre du haut : noir, filet fin, nom + logo (r) + version (ravenn 2.5b)
    if (g.getClipBounds().intersects (header.expanded (2)))
    {
        auto hb = header.toFloat();
        g.setColour (Colours::black);
        g.fillRect (hb);
        g.setColour (venom::edge);
        g.fillRect (Rectangle<float> (0, hb.getBottom() - 1.f, (float) getWidth(), 1.f));

        auto full = logoArea.toFloat();
        g.setColour (venom::text);
        const auto tf = venom::font (30.f * s, false, 0.1f);
        g.setFont (tf);
        g.drawText ("vck", full, Justification::centredLeft);
        const float nameW = GlyphArrangement::getStringWidth (tf, "vck");
        const auto rm = venom::rMark();
        const float ms = tf.getHeight() * 0.34f;
        g.setColour (Colours::white);
        g.fillPath (rm, rm.getTransformToScaleToFit (Rectangle<float> (full.getX() + nameW + 2.f * s, full.getCentreY() - tf.getHeight() * 0.42f, ms, ms), true));
        g.setColour (venom::dim);
        g.setFont (venom::font (10.5f * s));
        g.drawText (String ("v") + JucePlugin_VersionString + T ("  ·  vocoder"), full.withTrimmedLeft (nameW + ms + 8.f * s).translated (0, 4.f * s), Justification::centredLeft);
    }

    // latence (a gauche de bypass, comme ravenn)
    {
        auto ir = latArea.toFloat();
        const bool nl = proc.apvts.getRawParameterValue ("noLatency")->load() > 0.5f;
        g.setFont (venom::font (10.5f * s));
        g.setColour (venom::dim);
        g.drawText (nl ? String ("lat 0 ms") : "lat " + String (proc.uiLatencyMs.load(), 1) + " ms", ir.removeFromTop (ir.getHeight() * 0.5f), Justification::centredRight);
        g.drawText ("lim " + String (proc.uiLimGr.load(), 1) + " db", ir, Justification::centredRight);
    }


    auto tag = [&] (Component& c, const String& t)
    {
        if (! c.isVisible()) return;
        auto r = c.getBounds().toFloat().translated (0, -14.f * s).withHeight (13.f * s);
        g.setColour (venom::dim);
        g.setFont (venom::font (10.f * s, false, 0.08f));
        g.drawText (venom::lower (t), r, Justification::centred);
    };
    tag (bands, "bands"); tag (wave, "wave"); tag (mode, "mode"); tag (octave, "octave");
    tag (key, "key"); tag (scale, "scale"); tag (voiceRange, "voix"); tag (harmony, "harmony");
    tag (sync, "sync"); tag (rate, "rate"); tag (bpm, "bpm"); tag (transpose, "transp."); tag (clipGate, "gate");
    tag (source, "source"); tag (delayTime, "time");

    // doubleur : titres des colonnes de voix
    if (page == pgDoubler)
    {
        for (int i = 0; i < 4; ++i)
        {
            auto r = dblColsArea.toFloat();
            const float cw = r.getWidth() / 4.f;
            auto c = Rectangle<float> (r.getX() + cw * (float) i, r.getY(), cw, 16.f * s);
            const bool on = shownVoices == 2 || (shownVoices == 1 && i < 2);
            g.setColour (on ? venom::text : venom::dim.withAlpha (0.6f));
            g.setFont (venom::font (11.f * s, false, 0.08f));
            g.drawText ("voix " + String (i + 1), c, Justification::centred);
            if (i > 0)
            {
                g.setColour (venom::edge);
                g.fillRect (Rectangle<float> (c.getX(), r.getY() + 4.f * s, 1.f, r.getHeight() - 8.f * s));
            }
        }
    }
    if (page == pgCarrier)
    {
        // texte d'aide sur les sources : interligne reel (drawFittedText serre les lignes)
        AttributedString as;
        as.setJustification (Justification::topLeft);
        as.setWordWrap (AttributedString::byWord);
        as.setLineSpacing (5.f * s);
        as.append (venom::lower (T ("source (colonne de droite) :\n")), venom::font (12.f * s), venom::text);
        as.append (venom::lower (T ("· midi : joue des notes ou glisse un .mid. sans note pendant un instant, vck suit ta voix tout seul : jamais de silence.\n"
                                    "· auto : la porteuse suit ta voix, calée dans la gamme (onglet auto).\n"
                                    "· sidechain : un synthé externe envoyé dans l'entrée sidechain de vck.\n\n"
                                    "le synthé de cet onglet est la porteuse en midi et en auto.")),
                   venom::font (12.f * s), venom::dim);
        TextLayout tl;
        tl.createLayout (as, (float) carrierInfoArea.getWidth());
        tl.draw (g, carrierInfoArea.toFloat());
    }
    if (page == pgAuto)
    {
        auto a = autoInfoArea.toFloat();
        const float hz = proc.uiPitchHz.load(), tn = proc.uiTargetNote.load();
        const bool on = proc.uiAutoActive.load();
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (a, 6.f * s);
        g.setColour (venom::edge);
        g.drawRoundedRectangle (a.reduced (0.5f), 6.f * s, 1.f);
        g.setColour ((hz > 0.f && on) ? venom::accent : venom::dim);
        g.setFont (venom::font (28.f * s, false, 0.05f));
        g.drawText (on && tn >= 0.f ? venom::lower (noteName (tn)) : String ("--"), a.withTrimmedBottom (a.getHeight() * 0.38f), Justification::centred);
        g.setFont (venom::font (10.5f * s));
        g.setColour (venom::dim);
        g.drawText (on ? (hz > 0.f ? "voix " + String (hz, 0) + " hz" : T ("en écoute")) : T ("auto en pause (midi joue)"),
                    a.withTrimmedTop (a.getHeight() * 0.62f), Justification::centredTop);
    }

    // colonne de sortie : etat
    {
        auto a = statusArea.toFloat();
        g.setFont (venom::font (10.5f * s));
        const bool nl = proc.apvts.getRawParameterValue ("noLatency")->load() > 0.5f;
        const bool autoOn = proc.uiAutoActive.load();
        const int src = (int) proc.apvts.getRawParameterValue ("source")->load();
        String l1 = src == 2 ? String ("sidechain") : (autoOn ? (src == 0 ? T ("midi > auto (pas de note)") : String ("auto : suit la voix")) : String ("midi : notes"));
        String l2 = nl ? String ("no latency : 0 ms") : "hq : " + String (proc.uiLatencyMs.load(), 1) + " ms";
        String l3 = "limiteur " + String (proc.uiLimGr.load(), 1) + " db";
        g.setColour (autoOn ? venom::accent : venom::text);
        g.drawText (l1, a.removeFromTop (a.getHeight() / 3.f), Justification::centred);
        g.setColour (venom::dim);
        g.drawText (l2, a.removeFromTop (a.getHeight() / 2.f), Justification::centred);
        g.setColour (proc.uiLimGr.load() < -0.5f ? venom::cyan : venom::dim);
        g.drawText (l3, a, Justification::centred);
    }

    {
        g.setFont (venom::font (11.f * s));
        const bool host = proc.uiHostSync.load();
        g.setColour (host ? (proc.uiHostPlaying.load() ? venom::cyan : venom::dim) : venom::text);
        g.drawText (String (proc.uiBpm.load(), 1) + " bpm  " + (host ? (proc.uiHostPlaying.load() ? T ("host  ▸") : String ("host  ||")) : String ("free")),
                    midiInfoArea, Justification::centredRight);
    }
}

void VckEditor::paintOverChildren (juce::Graphics& g)
{
    using namespace juce;
    const float s = (float) getWidth() / baseW;
    if (shownBypass)
    {
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillRect (getLocalBounds().withTrimmedTop (header.getBottom()));
    }
    if (messageTicks > 0)
    {
        g.setColour (Colours::black.withAlpha (0.9f));
        g.fillRoundedRectangle (msgArea.toFloat(), msgArea.getHeight() * 0.5f);
        g.setColour (venom::accent);
        g.drawRoundedRectangle (msgArea.toFloat().reduced (0.5f), msgArea.getHeight() * 0.5f, 1.f);
        g.setFont (venom::font (12.5f * s));
        g.setColour (venom::text);
        g.drawFittedText (venom::lower (message), msgArea.reduced (roundToInt (14 * s), 2), Justification::centred, 2, 0.8f);
    }
    if (dragHover)
    {
        g.setColour (venom::accent);
        g.drawRect (getLocalBounds().reduced (roundToInt (6 * s)), jmax (1, roundToInt (2 * s)));
    }
}

void VckEditor::resized()
{
    using namespace juce;
    const float s = (float) getWidth() / baseW;
    venom::uiScale = s;
    if (sizeReady) proc.editorWidth = getWidth();   // sauve avec le projet (pas pendant la construction)

    auto R = [s] (float x, float y, float w, float h)
    {
        return Rectangle<int> (roundToInt (x * s), roundToInt (y * s), roundToInt (w * s), roundToInt (h * s));
    };
    // pages : zone 356..826 (les coordonnees de 1.2.0, 394..868, ramenees dans cette zone)
    constexpr float pageTop = 356.f, pageH = 470.f;
    auto P = [&] (float x, float y, float w, float h)
    {
        const float k = pageH / 474.f;
        return R (x, pageTop + (y - 394.f) * k, w, h * k);
    };
    // colonne de sortie : 354..868 en 1.2.0 -> 356..826
    auto O = [&] (float x, float y, float w, float h)
    {
        const float k = pageH / 514.f;
        return R (x, pageTop + (y - 354.f) * k, w, h * k);
    };
    panels.clear();
    auto panel = [&] (const char* t, Rectangle<int> a, int pg) { panels.push_back ({ T (t), a, pg }); };
    auto row = [&] (std::initializer_list<Component*> cs, float x, float y, float w, float h, float step)
    {
        int i = 0;
        for (auto* c : cs) { if (c != nullptr) c->setBounds (P (x + step * (float) i, y, w, h)); ++i; }
    };

    // ---- barre du haut (positions de ravenn)
    header = R (0, 0, baseW, 70);
    logoArea = R (14, 6, 236, 58);
    undoBtn.setBounds (R (254, 18, 46, 34));
    redoBtn.setBounds (R (302, 18, 46, 34));
    resetBtn.setBounds (R (350, 18, 54, 34));
    prevBtn.setBounds (R (410, 18, 28, 34));
    presetNameBtn.setBounds (R (440, 18, 170, 34));
    nextBtn.setBounds (R (612, 18, 28, 34));
    saveBtn.setBounds (R (644, 18, 56, 34));
    noLatency.setBounds (R (712, 18, 108, 34));
    latArea = R (824, 18, 72, 34);
    bypass.setBounds (R (902, 18, 84, 34));
    for (int i = 0; i < slotBtns.size(); ++i) slotBtns[i]->setBounds (R (996 + 30.f * (float) i, 18, 30, 34));
    copyBtn.setBounds (R (1118, 18, 36, 34));
    menuBtn.setBounds (R (1176, 18, 52, 34));
    msgArea = R (370, 76, 500, 30);

    const auto below = getLocalBounds().withTrimmedTop (header.getBottom());
    browser.setBounds (below);
    about.setBounds (below);
    if (clipPage != nullptr) clipPage->setBounds (below);

    // ---- ligne 1 : vue de la voix + MIDI (toujours visibles)
    panel ("voice view", R (12, 82, 796, 262), pgAlways);
    voiceView.setBounds (R (26, 108, 770, 228));
    panel ("midi", R (820, 82, 408, 262), pgAlways);
    midiInfoArea = R (1010, 90, 206, 18);
    roll.setBounds (R (834, 112, 380, 112));
    importMidiBtn.setBounds (R (830, 230, 106, 32));
    editMidiBtn.setBounds (R (938, 230, 76, 32));
    clearMidiBtn.setBounds (R (1016, 230, 62, 32));
    clipOn.setBounds (R (1080, 230, 68, 32));
    loop.setBounds (R (1150, 230, 70, 32));
    sync.setBounds (R (830, 288, 84, 30));
    rate.setBounds (R (918, 288, 96, 30));
    bpm.setBounds (R (1018, 288, 72, 30));
    transpose.setBounds (R (1094, 288, 62, 30));
    clipGate.setBounds (R (1160, 288, 58, 30));

    // ---- pied : ligne d'aide, onglets (comme ravenn), description du preset
    help.setBounds (R (12, 834, 1216, 30));
    tabArea = R (12, 872, 1188, 32);   // la poignee de redimensionnement reste libre a droite
    {
        auto t = tabArea;
        const int w = t.getWidth() / tabs.size();
        for (auto* b : tabs) b->setBounds (t.removeFromLeft (w).reduced (roundToInt (3 * s), 0));
    }

    // ---- colonne de sortie (toujours visible)
    panel ("output", O (1008, 354, 220, 514), pgAlways);
    source.setBounds (O (1022, 404, 192, 108));
    statusArea = O (1018, 518, 200, 54);
    robot.setBounds (O (1016, 580, 100, 132));
    voice.setBounds (O (1120, 580, 100, 132));
    width.setBounds (O (1016, 724, 100, 132));
    output.setBounds (O (1120, 724, 100, 132));

    // ---- VOCODER
    panel ("bandes", P (12, 394, 484, 474), pgVocoder);
    bands.setBounds (P (26, 440, 456, 30));
    bankView.setBounds (P (26, 478, 456, 226));
    row ({ &loFreq, &hiFreq, &sharp, &spread }, 20, 716, 114, 144, 118);
    panel ("analyse", P (508, 394, 488, 232), pgVocoder);
    row ({ &inGain, &gate, &attack, &release }, 516, 428, 90, 140, 94);
    freeze.setBounds (P (516 + 4 * 94 + 4, 478, 84, 34));
    panel ("timbre", P (508, 636, 488, 232), pgVocoder);
    row ({ &formant, &bright, &character, &sibil, &breath }, 516, 670, 90, 140, 94);

    // ---- CARRIER
    panel ("oscillateur", P (12, 394, 484, 474), pgCarrier);
    wave.setBounds (P (26, 440, 456, 30));
    mode.setBounds (P (26, 496, 280, 30));
    octave.setBounds (P (316, 496, 166, 30));
    row ({ &unison, &detune, &sub, &noise }, 20, 540, 114, 150, 118);
    row ({ &glide, &vibrato, &vibRate, &velSens }, 20, 704, 114, 150, 118);
    panel ("enveloppe & jeu", P (508, 394, 488, 232), pgCarrier);
    row ({ &envA, &envR, &bendRange }, 530, 428, 140, 140, 150);
    panel ("sources", P (508, 636, 488, 232), pgCarrier);
    carrierInfoArea = P (526, 668, 456, 190);

    // ---- AUTO
    panel ("gamme", P (12, 394, 484, 232), pgAuto);
    key.setBounds (P (26, 440, 456, 30));
    scale.setBounds (P (26, 496, 220, 30));
    voiceRange.setBounds (P (256, 496, 226, 30));
    drone.setBounds (P (26, 552, 140, 34));
    autoInfoArea = P (186, 538, 296, 78);
    panel ("correction", P (12, 636, 484, 232), pgAuto);
    row ({ &retune, &humanize, &tracking, &hold }, 20, 670, 114, 144, 118);
    panel ("pitch", P (508, 394, 488, 300), pgAuto);
    pitchGraph.setBounds (P (522, 424, 460, 258));
    panel ("harmonies", P (508, 706, 488, 162), pgAuto);
    harmony.setBounds (P (522, 762, 200, 30));
    row ({ &harmLevel, &harmWidth, &autoTrans }, 728, 730, 86, 132, 88);

    // ---- DOUBLER
    panel ("doubler", P (12, 394, 984, 170), pgDoubler);
    dblVoices.setBounds (P (26, 428, 96, 86));
    dblLink.setBounds (P (26, 520, 96, 32));
    row ({ &dblMix, &dblDirect, &dblWidth, &dblDetune, &dblDelay, &dblDrift, &dblRate, &dblHpf, &dblLpf }, 132, 424, 92, 134, 95);
    panel ("voix", P (12, 576, 984, 292), pgDoubler);
    dblColsArea = P (20, 604, 968, 258);
    for (int v = 0; v < 4; ++v)
        for (int k = 0; k < 4; ++k)
        {
            const float x = 24.f + (float) v * 242.f + (float) (k % 2) * 116.f;
            const float y = 624.f + (float) (k / 2) * 120.f;
            dblVoiceKnobs[v * 4 + k]->setBounds (P (x, y, 110, 116));
        }

    // ---- EFFECTS
    panel ("couleur", P (12, 394, 484, 232), pgEffects);
    row ({ &drive, &lowCut, &highCut, &comp }, 20, 428, 114, 140, 118);
    panel ("modulation", P (508, 394, 488, 232), pgEffects);
    row ({ &ensemble, &ensRate, &phaser, &phRate, &phDepth }, 516, 428, 90, 140, 94);
    panel ("delay", P (12, 636, 484, 232), pgEffects);
    row ({ &delayMix, &delayFb, &delayTone }, 20, 670, 114, 140, 118);
    delayTime.setBounds (P (374, 690, 110, 30));
    pingPong.setBounds (P (374, 742, 110, 34));
    panel ("reverb", P (508, 636, 488, 232), pgEffects);
    row ({ &reverb, &revSize, &revPre, &revDamp, &revWidth }, 516, 670, 90, 140, 94);

    background = {};
    browser.toFront (false);
    if (clipPage != nullptr) clipPage->toFront (false);
    about.toFront (false);
    skin.applyLayout();   // toujours en dernier (ecosysteme)
    repaint();
}

//==============================================================================
void AboutPanel::paint (juce::Graphics& g)
{
    using namespace juce;
    g.fillAll (Colours::black.withAlpha (0.82f));
    const float s = (float) getWidth() / 1240.f;
    auto box = getLocalBounds().toFloat().withSizeKeepingCentre (620.f * s, 470.f * s);
    venom::drawPanel (g, box, s);
    venom::drawPanelTitle (g, box, T ("à propos"), s);
    auto a = box.reduced (34.f * s, 30.f * s).withTrimmedTop (22.f * s);

    g.setColour (venom::text);
    const auto tf = venom::font (40.f * s, false, 0.1f);
    g.setFont (tf);
    auto top = a.removeFromTop (52.f * s);
    g.drawText ("vck", top, Justification::centredLeft);
    const float nameW = GlyphArrangement::getStringWidth (tf, "vck");
    const auto rm = venom::rMark();
    const float ms = tf.getHeight() * 0.3f;
    g.setColour (Colours::white);
    g.fillPath (rm, rm.getTransformToScaleToFit (Rectangle<float> (top.getX() + nameW + 3.f * s, top.getCentreY() - tf.getHeight() * 0.4f, ms, ms), true));

    const bool nl = proc.apvts.getRawParameterValue ("noLatency")->load() > 0.5f;
    const String lines[] = {
        String ("version ") + JucePlugin_VersionString + T ("  ·  vocoder temps réel (voix + porteuse midi / auto / sidechain)"),
        T ("formats : vst3, au (mac), standalone  ·  macos + windows"),
        T ("latence actuelle : ") + (nl ? String ("0 ms (no latency)") : String (proc.uiLatencyMs.load(), 1) + T (" ms (hq, compensée par le daw)")),
        T ("compilé le ") + [] {
            // __DATE__ = "Dec  8 2026" -> "8 déc. 2026"
            const auto d = StringArray::fromTokens (__DATE__, " ", "");
            const char* en[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
            const char* fr[] = { "janv.", "févr.", "mars", "avr.", "mai", "juin", "juil.", "août", "sept.", "oct.", "nov.", "déc." };
            for (int i = 0; i < 12 && d.size() == 3; ++i)
                if (d[0] == en[i]) return d[1] + " " + T (fr[i]) + " " + d[2];
            return String (__DATE__);
        }(),
        {},
        T ("raccourcis :"),
        T ("· potard : glisser = régler, ctrl / cmd / maj + glisser = réglage fin"),
        T ("· double-clic = valeur par défaut, clic droit = taper une valeur"),
        T ("· glisser un .mid sur la fenêtre = l'importer ; un .preset = l'importer"),
        T ("· piano roll : p crayon, e sélection, q quantize, ctrl+z annuler"),
        T ("· coin en bas à droite : redimensionner (taille gardée avec le projet)"),
        {},
        T ("documentation : github.com/rushalaprod-cyber/vck"),
    };
    g.setFont (venom::font (13.f * s));
    for (auto& l : lines)
    {
        g.setColour (l.startsWith ("raccourcis") || l.startsWith ("version") ? venom::text : venom::dim);
        g.drawFittedText (l, a.removeFromTop (24.f * s).toNearestInt(), Justification::centredLeft, 1, 0.8f);
    }
    g.setColour (venom::dim.withAlpha (0.7f));
    g.setFont (venom::font (11.f * s));
    g.drawText (T ("clic pour fermer"), a, Justification::bottomRight);
}
