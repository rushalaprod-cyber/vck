# vck — vocoder

Vocoder VST3 / AU / application autonome, Windows et macOS (Apple Silicon + Intel).
Charte graphique commune de la suite (**VENOM**, comme ravenn) et membre de l'**écosystème** (look et disposition réglables depuis le hub).

![vck](dist/apercu-interface.png)

## Installer

Télécharge l'installeur dans la page **Releases** du dépôt :

- **Windows** : `vck-1.2.1-windows-setup.exe` → installe le VST3 (`C:\Program Files\Common Files\VST3`) et l'application.
- **macOS** : `vck-1.2.1-macos.pkg` → installe VST3, AU et l'application.
  Le plugin n'est pas notarisé : si macOS bloque l'installeur, clic droit → **Ouvrir**.

## Nouveautés 1.2.1

- **Temps réel** : plus aucune allocation mémoire ni appel à l'hôte sur le thread audio (0 dans 7 scénarios mesurés, contre 906 allocations et 505 libérations en 1.2.0) ; la bascule **NO LATENCY** se fait en fondu, sans note bloquée ; le clip MIDI s'édite pendant la lecture sans verrou ; le banc de filtres se recalcule par lots (SHARP / LOW / HIGH / bandes) ; limiteur à coût constant ; bypass de l'hôte aligné sur la latence ; slots A / B / C / D sauvés avec le projet.
- **Son** : celui de 1.2.0. En régime établi, écart de −78,8 dB sur les 35 presets, qui n'est qu'un gain de +0,001 dB (−152 dB une fois ce gain retiré) ; seuls changent le démarrage (le limiteur 1.2.0 démarrait atténué) et la bascule NO LATENCY (fondu de 3 ms). Détails : `docs/vck-1.2.1.md`.
- **Interface** : charte VENOM (noir, un accent, police Aldine, minuscules, potards sans zoom), barre du haut avec menu **⋯**, ligne d'aide en bas, onglets en bas, fenêtre redimensionnable.

## Fenêtre et menu ⋯

- Ouverture à **930 x 690** (75 %). Coin en bas à droite pour redimensionner, de 70 % (868 x 644) à 150 % (1860 x 1380), proportions gardées.
- La taille est **sauvée avec le projet**. Une taille invalide (ancien projet, fichier abîmé) ou plus grande que l'écran revient à une taille valide.
- Menu **⋯** : presets, sauver / importer / exporter, dossier des presets, **taille de la fenêtre** (70 à 150 %, « ouvrir les nouvelles fenêtres à cette taille », « revenir à la taille par défaut »), **look** (12 looks VENOM, gardés sur cette machine), **aide au survol**, **documentation** (cette page), **à propos** (version, formats, latence, raccourcis).
- Page des presets : clic droit sur un preset utilisateur = **renommer** ou **supprimer** (corbeille).

## En 30 secondes

1. Mets **vck** sur ta piste de voix.
2. Choisis la **SOURCE** (ce qui joue les notes du robot) :
   - **AUTO** : rien à faire, chante — la porteuse suit ta voix, calée dans la gamme (KEY / SCALE), avec harmonies possibles.
   - **MIDI** : joue des notes sur la piste de vck, ou **glisse un fichier `.mid`** dans la fenêtre.
     Le clip se cale tout seul sur le **BPM du DAW** (et suit la lecture), ou tourne en boucle au BPM réglé en mode **FREE**.
   - **SIDECHAIN** : un synthé externe envoyé dans l'entrée sidechain de vck.
3. Choisis un preset.

## Presets

Calés sur des sons célèbres (inspirations, pas des samples) :

| Catégorie | Presets |
|---|---|
| **DAFT PUNK** | Around The World, Harder Better Faster, Digital Love, Something About Us, One More Time, Robot Rock, Lose Yourself To Dance, Instant Crush, Television Rules The Nation |
| **CLASSIQUES** | The Robots (Kraftwerk), Mr. Blue Sky (ELO), I Thought It Was You (Herbie Hancock), Computer Love (Zapp), O Superman (Laurie Anderson), Sexy Boy (Air), Intergalactic (Beastie Boys) |
| **MODERNES** | Hide And Seek (Imogen Heap), Woods (Bon Iver), Friends / Prismizer (Francis and the Lights), Talkbox Funk, Hyperpop Robot |
| **DOUBLEUR** | Doubleur 2 voix, Doubleur 4 voix, Doubleur ADT serré, Doubleur Ultra Large, Robot + Voix doublée |
| **CRÉATIFS** | Chœur Céleste, Murmure, Basse Vocoder, Chipmunk Bot, Démon, Radio Robot, Phaser Spatial |

Tes presets : bouton **SAVE** (dossier `Documents/vck/Presets`).

## Ce qu'il y a dedans

**En-tête comme ravenn** : UNDO / REDO / RESET, page de presets (catégories, recherche, SAVE / IMPORT / EXPORT / DOSSIER), **NO LATENCY**, latence affichée, BYPASS, slots A / B / C / D, menu ⋯.
Un preset ne change jamais ta **gamme** (KEY / SCALE), ton clip MIDI, ton niveau d'entrée ni ta sortie.

- **VOCODER** — 8 à 64 bandes, vrais passe-bandes de **Butterworth** (8e ordre en analyse, 6e en synthèse) calculés en tableaux (vectorisés).
  Sortie de chaque bande bornée échantillon par échantillon : aucun pic, aucun clic, même au changement de preset ou du nombre de bandes (fondu enchaîné).
  INPUT, GATE (hystérésis + maintien), ATTACK, RELEASE, LOW / HIGH (plage du banc), SHARP, SPREAD (bandes en stéréo), FORMANT, BRIGHT, CHARACTER, CONSONNES, SOUFFLE, FREEZE.
- **CARRIER** — synthé anti-aliasé (SAW, SQUARE, PULSE, SUPER, BUZZ, NOISE), unisson 7 voix, SUB, glide, vibrato + vitesse, vélocité, pitch bend.
- **AUTO** — détection YIN (~1 cent), gamme, tessiture (évite les erreurs d'octave), DRONE, RETUNE, HUMANIZE, TRACKING, HOLD, harmonies (octave, quinte, accord, chœur) + niveau, transposition, graphe de hauteur en direct.
  En source **MIDI sans note**, vck suit ta voix tout seul : jamais de silence.
- **DOUBLER** façon Waves Doubler — 2 ou 4 voix réglables une par une (retard, désaccord, panoramique, gain) + MIX, DIRECT, WIDTH jusqu'à 200 %, DRIFT, RATE, HPF / LPF.
  Algorithme à découpe synchrone : désaccord exact au cent, sans effet de peigne.
- **EFFECTS** — DRIVE (anti-repliement), LOW / HIGH CUT, COMP, ENSEMBLE, PHASER, DELAY (BPM, feedback, tone, ping-pong), REVERB (taille, pré-délai, amortissement, largeur).
- **Sortie** — niveau automatique, limiteur transparent (avec anticipation en HQ), largeur stéréo.
- **HQ / NO LATENCY** — en HQ (17,5 ms compensés par le DAW), la hauteur est détectée avant que la voix n'arrive : le robot attaque juste. NO LATENCY = zéro latence pour chanter en direct.
- **Clip MIDI + piano roll** (repris d'oraclee) — importe un `.mid` ou écris tes notes : crayon / sélection, déplacer, allonger, dupliquer, copier-coller, vélocité, quantize, grille (1/1 à 1/32, triolets), longueur de la boucle en mesures, undo / redo, export `.mid`.
  Tout est en mesures : le clip suit le BPM du DAW à l'échantillon près (ou le BPM réglé en FREE), ½ / 1x / 2x, transposition, **GATE** (longueur jouée des notes), sauvé avec le projet.
- **LINK** du doubleur : tourne un réglage d'une voix, les autres suivent en proportion. **WIDTH** des harmonies AUTO : harmonies écartées en stéréo.

| | |
|---|---|
| ![auto](dist/apercu-auto.png) | ![doubler](dist/apercu-doubler.png) |
| ![effects](dist/apercu-effects.png) | ![presets](dist/apercu-presets.png) |
| ![piano roll](dist/apercu-piano-roll.png) | ![carrier](dist/apercu-carrier.png) |

## Compiler

```
cmake -B build
cmake --build build --config Release --target vck_VST3 vck_Standalone vckTest vckRtCheck
build/vckTest_artefacts/Release/vckTest
build/vckRtCheck_artefacts/Release/vckRtCheck
```

- `vckTest` rend tous les presets, vérifie la précision MIDI / BPM, le suivi de hauteur, l'intelligibilité, la performance, les points de l'audit 1.2.1 (allocations, pire bloc, bascule NO LATENCY, fin de boucle, édition du clip sur deux threads, sauvegarde / restauration, presets, cas limites, bypass), la fenêtre (taille d'ouverture, limites, menu, aucun chevauchement à 4 tailles x 5 pages) et produit les captures `dist/apercu-*.png`.
- `vckRtCheck` compte les allocations sur le thread audio, scénario par scénario (Linux : malloc + new ; macOS / Windows : new seulement).
- `vckRender` + `Tests/compare_ref.py` : rendus de référence pour comparer le son entre deux versions.

Écosystème : `modules/eco_skin` est une copie de `ecosysteme/juce/eco_skin` (spec de skin 1, module 1.0.0, commit 24a7960 du 1er déc. 2026).

Chaque push compile Windows + macOS sur GitHub Actions ; un tag `v*` publie les installeurs dans une release.
