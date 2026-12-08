# vck 1.2.1 : bilan de la refonte

Branche `claude/project-thread-3gb1dh` (pas fusionnée dans `main`). Base : vck 1.2.0 (commit 59b5489).
Audit de départ : `AUDIT-vck.md` (26 points + 6 questions).

## 1. Matrice de l'audit

Chaque point a été vérifié dans le code 1.2.0 et, quand c'était mesurable, par un test sur 1.2.0
(compteur d'allocations `vckRtCheck`, scénarios reproduits).

| # | Point | Statut sur 1.2.0 | Preuve | 1.2.1 |
|---|---|---|---|---|
| P0-1 | Latence changée depuis le thread audio | **Confirmé** | `setLatencySamples` appelé dans `processBlock` (lecture du code) ; 3 allocations en démarrant en NO LATENCY puis HQ ; note-off perdue pendant la bascule (note bloquée) ; saut de 0,48 à la bascule | Corrigé : latence annoncée par minuterie (thread message), bascule en fondu de 3 ms, notes en attente décalées, limiteur préalloué |
| P0-2 | File MIDI qui alloue | **Confirmé** | 800 allocations + 400 libérations (notes, bend, sysex) | Corrigé : file fixe de 8192 événements POD, sortie MIDI du clip sans `MidiBuffer` |
| P0-3 | `ClipPlayer` alloue quand le clip change | **Confirmé** | `sent.assign` ; `std::stable_sort` alloue aussi | Corrigé : tableaux fixes (4096 notes max), `std::sort` avec ordre d'arrivée |
| P0-4 | Clip partagé par `SpinLock` + copie | **Confirmé** | 103 allocations + 102 libérations en éditant pendant la lecture | Corrigé : pointeur atomique publié / adopté / libéré côté message ; édition sur deux threads testée (810 éditions, 0 allocation audio) |
| P0-5 | Recalcul du banc pendant SHARP / LOW / HIGH | **Partiellement confirmé** | Conception complète 64 bandes = 53 µs : pic réel mais modéré | Corrigé : conception par lots (budget selon la taille du bloc), adoptée d'un coup |
| P0-6 | Pics de CPU (YIN, raccords du doubleur, limiteur) | **Partiellement confirmé** | Limiteur O(n) par échantillon : confirmé. YIN et raccords : coût réel, mais pire bloc mesuré < 20 % du budget | Limiteur en O(1) (résultat identique). Raccords décalés essayés puis **retirés** (changeaient le son des presets à 4 voix). YIN inchangé |
| P0-7 | Pas de test à petit buffer / pire bloc | **Confirmé** | — | Tests à 32 / 64 / 128 / 512 : pire bloc 17 / 14 / 10 / 9 % du budget (Linux, cloud) |
| P1-8 | Jamais validé sur une vraie voix | **À investiguer** | Pas de voix réelle ni de DAW dans le cloud | Non fait ici : test de rush en DAW nécessaire |
| P1-9 | Intelligibilité (consonnes, basses) | À investiguer | Mesures sur voix de synthèse seulement | Non traité (pas de changement de son sans voix réelle) |
| P1-10 | Bascule MIDI → AUTO après 0,8 s | Confirmé (comportement voulu) | Code | Gardé tel quel, voir question 2 |
| P1-11 | Niveau automatique à constante fixe | Confirmé | Code | Non traité (feuille de route 1.3) |
| P1-12 | Limiteur NO LATENCY sans anticipation | Confirmé | Code | Non traité (feuille de route 1.3) |
| P1-13 | AUTO un peu en retard en NO LATENCY | Confirmé par lecture | Fenêtre YIN ~17 ms | Non traité (inhérent sans latence) |
| P1-14 | Doubleur sans feedback / filtre par voix | Confirmé | Code | Non traité (feuille de route) |
| P2-15 | Piano roll : accords, gamme, transport | Confirmé | Code | Non traité (1.4) |
| P2-16 | Presets : ni suppression ni renommage | Confirmé | `remove` sans bouton | **Corrigé** : clic droit sur un preset utilisateur = renommer / supprimer (corbeille) ; liste défilante |
| P2-17 | Slots A-D non sauvés | **Confirmé** | Test de sauvegarde | **Corrigé** : slots A-D dans l'état du projet |
| P2-18 | Pas de MIDI learn / macros | Confirmé | — | Non traité |
| P2-19 | Accessibilité (petits textes) | Confirmé | Captures | Partiellement : charte VENOM, minuscules, aide en bas ; les valeurs sous les potards restent petites à 70-75 % (≈ 8 px) |
| P2-20 | macOS non signé / notarisé | Confirmé | — | Décision de rush (question 4) |
| P2-21 | Pas d'AAX | Confirmé | — | Décision de rush (question 5) |
| P3-22 | `Dsp.h` en un seul en-tête | Confirmé | 1391 lignes | Non traité (découpage = risque sans gain audible) |
| P3-23 | Constantes magiques | Confirmé | — | Non traité |
| P3-24 | Mise en page en coordonnées absolues | Confirmé | — | Partiellement : nouvelle mise en page testée à 4 tailles x 5 pages (aucun chevauchement, rien hors fenêtre) |
| P3-25 | Commentaires sans accents | Confirmé | — | Inchangé (choix d'encodage) |
| P3-26 | MSBuild et chemins longs | Non reproduit ici | Pas de Windows local | Non vérifié |

Trouvés en plus pendant la vérification (absents de l'audit) :

- **Fin de boucle du clip** : la dernière note pouvait rester tenue après la boucle (1 note-on, 0 note-off) → corrigé et testé.
- **Bypass de l'hôte** non aligné sur la latence (le bypass JUCE par défaut suppose une latence nulle) → corrigé (écart −91,7 dB avec l'entrée retardée).
- **Limiteur au démarrage** : en 1.2.0, la fenêtre d'anticipation partait de zéro, donc la sortie démarrait atténuée et remontait en ~0,3 s (constante de 80 ms), à chaque lecture préparée et à chaque retour en HQ ; ensuite le gain restait bloqué à −0,001 dB (arrondi). En 1.2.1 la sortie démarre à son niveau.

## 2. Son : comparaison avec 1.2.0

Rendus des 35 presets (`vckRender`, voix de synthèse, 6 s, 48 kHz, blocs de 256) comparés à ceux de 1.2.0 :

- Régime établi (après 1,5 s) : écart −78,8 dB pour tous les presets. Ce reste est un gain pur de +0,001 dB (le limiteur 1.2.0 bloqué à −0,001 dB, voir ci-dessus) : une fois ce gain retiré, écart −152 dB.
- NO LATENCY, notes jouées après la bascule : écart ≤ −106,8 dB (la plupart des presets identiques à l'échantillon).
- Différences restantes, toutes expliquées : le démarrage (limiteur 1.2.0 atténué au départ) et la bascule NO LATENCY (fondu de 3 ms au lieu d'un changement brutal, donc notes décalées de ~3 ms si elles arrivent pendant la bascule : même niveau RMS, spectre à ±0,6 dB).
- Les raccords décalés du doubleur ont été retirés parce qu'ils changeaient le son (−9,1 dB d'écart sur « Doubleur 4 voix ») : comportement 1.2.0.

Le comportement avec une vraie voix dans un DAW **n'a pas été testé** (pas de DAW dans le cloud).

## 3. Interface

Charte VENOM de la suite (copie de venom 8b7df52 : noir, un accent, police Aldine, minuscules, potards sans zoom au survol, 12 looks), barre du haut façon ravenn, menu ⋯ (toutes les entrées testées ou reliées à une fonction existante), ligne d'aide en bas, onglets en bas, page « à propos ». Fenêtre : 930 x 690 à l'ouverture, 868 x 644 à 1860 x 1380, proportions fixes, taille sauvée avec le projet, taille invalide ou plus grande que l'écran ramenée à une taille valide. Écosystème : `modules/eco_skin` (spec 1, module 1.0.0).

Retiré : l'image du corbeau et la pochette floutée en fond (charte VENOM : fond noir uni + lignes de fuite).

## 4. Les 6 questions de l'audit

1. **P0 avant toute nouvelle fonction** : oui, appliqué.
2. **Bascule MIDI → AUTO** : gardée telle quelle en 1.2.1 (pas de changement de son sans test réel). Proposition pour 1.3 : délai réglable, ou bascule seulement si aucune note n'est jamais arrivée. **À trancher par rush.**
3. **Vocoder FFT haute définition** : pas en 1.2.1. À évaluer en 1.3, après des tests sur voix réelles (sinon on ne sait pas ce qu'il faut améliorer).
4. **Signature / notarisation macOS** : demande un compte Apple Developer payant. **Décision de rush.**
5. **AAX** : demande un compte Avid + la signature PACE. **Décision de rush.**
6. **pluginval en CI** : ajouté (pluginval 1.0.4, niveau 5, sans les tests graphiques, informatif : un échec est signalé sans bloquer l'installeur). Lancé en local sur le VST3 Linux : **SUCCESS**. Batterie de voix réelles : pas de fichiers ici, à fournir ou à choisir avec rush.

## 5. Tests

Faits (Linux, cloud) :

- `vckTest` Release **et** Debug : tous les tests passent (anciens tests gardés + sections 1.2.1 : allocations, pire bloc, bascule NO LATENCY, fin de boucle, édition du clip sur deux threads, sauvegarde / restauration, presets, cas limites 44,1 à 192 kHz et blocs de 1 à 4096, bypass, fenêtre).
- `vckRtCheck` : aucune allocation sur le thread audio (7 scénarios ; 1.2.0 : 906 allocations + 505 libérations).
- pluginval niveau 5 sur le VST3 Linux : SUCCESS.
- Compilation VST3 + Standalone Linux.

Sur GitHub Actions (Mac + Windows) : voir le run du commit livré (tests, `vckRtCheck`, pluginval, auval sur Mac).

Restant (impossible dans le cloud) :

- Écoute et test en DAW avec une vraie voix (FL Studio, Ableton Live 12) : bascule NO LATENCY en lecture, édition du clip pendant la lecture, redimensionnement, menu ⋯, presets, slots A-D rechargés avec le projet.
- Allocations sur macOS / Windows : seul `operator new` est compté (pas `malloc`).
- pluginval aux niveaux > 5 et avec les tests graphiques.

## 6. Feuille de route mise à jour

- **1.2.1** (cette version) : robustesse temps réel, interface VENOM, fenêtre, presets, slots. En attente du test de rush en DAW.
- **1.3 — son** : banc de voix réelles, écoute preset par preset, intelligibilité (P1-9), niveau automatique réglable (P1-11), limiteur NO LATENCY (P1-12), décision sur la bascule MIDI → AUTO, étude d'un mode FFT.
- **1.4 — confort** : piano roll (accords, gamme, transport), favoris, MIDI learn, accessibilité (tailles de texte), découpage de `Dsp.h`.
- **Décisions de rush** : notarisation macOS, AAX.
