# Confine : dossier de conception

Confine est une réverbération d’ambiance extrême, en VST3, AU et CLAP, qui va de l’écho rythmique à la nappe infinie avec un seul moteur. La V1 vise macOS ; Windows et Linux sont compilés et testés en CI, sans garantie d’usage.

## Décisions structurantes

JUCE 9 porte le projet, et CLAP passe par une extension tierce, car JUCE 9.0.7 ne sait pas le produire seul. Voir [ADR 0001](adr/0001-versions-des-dependances.md).

| Sujet | Choix | Raison |
| --- | --- | --- |
| Framework | JUCE 9.0.x, C++20, CMake | VST3 et AU intégrés, trois systèmes, large documentation |
| CLAP | clap-juce-extensions, commit figé | Licence MIT, compatible JUCE 9 sur sa branche principale seulement |
| AU | AUv2 | Suffit à Live et Reaper sur Mac |
| Hôtes de test | Ableton Live (VST3, AU) et Reaper (VST3, AU, CLAP) | Live ne charge pas CLAP : ce format se valide dans Reaper |
| Licence | AGPLv3, dépôt public dès J0 | JUCE est en double licence AGPLv3 ou commerciale ; le SDK VST3 est [sous MIT depuis la 3.8](https://steinbergmedia.github.io/vst3_dev_portal/pages/VST+3+Licensing/VST3+License) |
| Interface | Dessin vectoriel JUCE, sans WebView | Même rendu partout, pas de moteur web à gérer sous Linux |
| Moteur audio | Bibliothèque C++ sans dépendance à JUCE | Tests hors hôte, rapides et reproductibles |
| Langue | Interface en anglais, textes dans un seul fichier | Usage des stations audio ; une version française reste facile |

**Plan B pour CLAP.** Si l’extension casse avec une mise à jour de JUCE, on reste sur la version figée. JUCE prépare ses [fonctions CLAP avec AudioProcessor v2](https://forum.juce.com/t/juce-9-is-available-now/69175), encore en développement.

## Périmètre

La V1 tient en un moteur, 30 paramètres et une fenêtre. Tout le reste attend que ce moteur sonne bien.

**Dans la V1**

- Effet stéréo (mono vers stéréo et stéréo vers stéréo), de 44,1 à 192 kHz, latence nulle
- Moteur unique couvrant écho, grappes d’échos, réverbération dense, montée inversée et gel
- Synchronisation au tempo du pré-délai et de la taille
- Presets d’usine et utilisateur, comparaison A/B, annulation
- Ducking de l’effet et, au choix, du son direct, commandé par l’entrée ou par un side-chain ([ADR 0019](adr/0019-ducking.md))
- Interface vectorielle redimensionnable de 75 à 200 %

**Hors V1**

- Modes multiples, surround, AAX, AUv3, iOS
- Installateur signé et notarié : la V1 publie les sources, et chacun compile
- Télémétrie, licence, mise à jour automatique : jamais

**Règle d’originalité.** Blackhole et Supermassive servent de références d’écoute et d’usage. On ne reprend ni leur nom, ni leur apparence, ni leurs presets, et on ne désassemble pas leurs binaires.

## Moteur audio

Le moteur est un réseau de 16 lignes à retard rebouclées (*feedback delay network*). Un [prototype C++](prototype/fdn.cpp) de cette structure a servi à vérifier les règles ci-dessous.

```mermaid
flowchart LR
  IN["Entrée et pré-délai<br/>Pre-delay, Freeze"] --> SH["Montée<br/>Shape"]
  SH --> DI["Diffusion<br/>Density"]
  DI --> DL["16 lignes à retard<br/>Size, Spread, Rate, Depth"]
  DL --> FB["Retour<br/>Decay, Low et High decay, matrice"]
  FB --> DL
  DL --> TO["Timbre et largeur<br/>Low cut, High cut, Width"]
  TO --> MX["Mélange et sortie<br/>Mix, Output"]
  IN -- "son direct" --> MX
```

Le son direct contourne l’effet (seul le ducking peut le baisser). À Shape négatif, la montée rejoint la sortie juste après la diffusion, en proportion du réglage.

### Règles de calcul

1. **Longueur des lignes.** `D_i = Size × exp(−Spread × ln(12) × u_i)`, avec `u_0 = 0` et les autres `u_i` répartis de 0 à 1, légèrement décalés par un tirage fixe. À Spread 0, les 16 lignes sont égales. À 100 %, la plus courte vaut un douzième de Size.
2. **Gain de retour.** `g_i = 10^(−3 × D_i / Decay)`. La durée reste juste quelle que soit la taille.
3. **Matrice de retour.** Quatre étages de rotations 2×2 d’angle `Density × π/4`. Elle est orthogonale à tout réglage : identité à 0 %, mélange complet à 100 %.
4. **Amortissement.** Dans la boucle, les graves (sous 250 Hz) et les aigus (au-dessus de 4 kHz) reçoivent leur propre gain, jamais supérieur à `g_i`, par des filtres en plateau du second ordre. La boucle reste donc stable.
5. **Montée (Shape).** 128 prises aléatoires par canal sous une enveloppe montante, sur `min(Decay, 4 s)`. À −100, seule la montée sort, puis le son s’arrête. Entre 0 et +100, la montée alimente la boucle ([ADR 0011](adr/0011-montee.md)).
6. **Freeze.** L’entrée de l’effet se ferme (le son direct passe toujours), les gains passent à 1, l’amortissement et la modulation s’effacent en 50 ms. Les retards s’arrêtent sur des valeurs entières, sinon l’interpolation use les aigus. Size et Spread attendent le relâchement ([ADR 0012](adr/0012-freeze.md)).
7. **Decay infini.** Les gains passent à 1 et l’entrée reste ouverte ([ADR 0013](adr/0013-infini-et-plafond.md)). Un écrêtage doux dans chaque ligne borne l’énergie, et un garde-fou sur l’effet tient la crête sous +6 dBFS.
8. **Changement de Size ou Spread.** Fondu de 50 ms entre deux têtes de lecture, sans glissement de hauteur.
9. **Modulation.** Depth fixe l’écart de hauteur maximal en cents. L’excursion est limitée à 20 ms et au quart de la ligne ; l’affichage donne l’écart réellement obtenu, sur la ligne médiane, dès qu’il manque au moins un cent (« 50 → 2 ct »). La modulation agit sur la sortie des lignes, hors boucle ([ADR 0010](adr/0010-modulation.md)). Swirl en fait entrer une part dans la boucle : le mouvement s’accumule alors d’un écho à l’autre ([ADR 0017](adr/0017-caractere.md)).
10. **Diffusion.** Avant le réseau, quatre passe-tout de Schroeder en série par canal, de 0,7 à 8 ms ([ADR 0006](adr/0006-diffusion-de-l-entree.md)). Le coefficient vaut `0,5 × Density` et le signal diffusé se mêle au signal sec à puissance constante, selon Density. À 0 %, l’entrée traverse l’étage telle quelle, sans retard.
11. **Pré-délai.** Seule l’entrée de l’effet est retardée, avant la diffusion. Un changement de Pre-delay fond en 50 ms entre deux têtes de lecture, sans glissement de hauteur ([ADR 0007](adr/0007-pre-delai.md)). La traîne annoncée à l’hôte inclut le pré-délai, la montée éventuelle et, si le réseau est entendu, Decay augmenté de Size + 120 ms ([ADR 0011](adr/0011-montee.md)).
12. **Timbre, largeur et niveau.** Sur l’effet seul : Sweep, un passe-bande résonant de 142 Hz à 3,4 kHz ([ADR 0017](adr/0017-caractere.md)), puis Low cut et High cut à 12 dB par octave, retirés du calcul sur Off, puis Width en mid/side, qui garde la somme mono. Output s’applique en dernier, son direct compris ([ADR 0008](adr/0008-timbre-largeur-et-niveau.md)).

13. **Heat.** Transformer sépare chaque ligne à 280 Hz. Le grave sature plus tôt que le reste du spectre (gains de 140 et 8 avant la saturation, compensés après). Chaque ligne mêle à son signal une version saturée, selon la racine du réglage, puis rend une part de ce que Decay lui retire à chaque passage, 12 dB au plus. La part vaut 0,8 à 90 % puis 1,3 à 100 % : au-delà de 1, vers 94 %, la traîne s’auto-entretient et est annoncée infinie à l’hôte. En Decay infini, un gain de `0,35 × Heat` compense l’usure du saturateur. Le garde-fou de l’effet est actif dès que Heat dépasse 0 ([ADR 0021](adr/0021-heat-transformer.md)).

14. **Shimmer.** L’octave au-dessus est ajoutée à ce qui entre dans le réseau, après la diffusion, une seule fois : la boucle ne retranspose pas. Le mélange garde la puissance de l’entrée, et le garde-fou de l’effet est actif dès que Shimmer dépasse 0 ([ADR 0020](adr/0020-caractere-repris.md)).

15. **Ducking.** L’effet (après le garde-fou) et le son direct baissent, chacun de son réglage, quand le signal de commande (entrée ou side-chain) dépasse Threshold : de 0 au seuil à `réglage × 24 dB` 6 dB au-dessus. Attaque de 10 ms ; Release est le temps de retour d’une baisse complète. La boucle ne change pas, le son direct non plus tant que Duck dry est à 0 ([ADR 0019](adr/0019-ducking.md)).

### Ce que le prototype a montré

| Essai (48 kHz) | Résultat | Conséquence |
| --- | --- | --- |
| Durée mesurée, Decay de 2 à 30 s, Spread 62 et 100 % | Écart maximal de 0,4 % | Formule retenue |
| Même essai, Spread 0 % | Écart maximal de 3,9 % | Échos espacés : la mesure est plus grossière |
| Decay de 0,5 s | 8,5 à 9,5 % trop long | La diffusion ajoute sa propre traîne |
| Freeze pendant 60 s | Dérive de −0,06 dB | Seuil de 0,5 dB réaliste |
| Decay infini, bruit à pleine échelle, 10 min | Stable, mais crête à +12,7 dBFS | Plafond à abaisser : voir CONF-23 |

Le prototype ne couvre ni la modulation, ni les fondus, ni les fréquences d’échantillonnage autres que 48 kHz.

## Paramètres

Chaque réglage affiche une valeur physique quand elle existe. Les identifiants sont définitifs dès la première version : les changer casserait les sessions enregistrées.

| Nom | Identifiant | Plage | Défaut | Ce qu’on entend |
| --- | --- | --- | --- | --- |
| Pre-delay | `pre_delay` | 0 à 2000 ms | 40 ms | Silence avant l’effet |
| Pre-delay sync | `pre_delay_sync` | Off, 1/64 à 1/1, pointées | Off | Pré-délai calé au tempo |
| Shape | `shape` | −100 à +100 | 0 | Montée coupée, départ direct ou lente éclosion |
| Size | `size` | 10 à 2000 ms, log | 320 ms | De la pièce à l’écho distinct |
| Size sync | `size_sync` | Off, 1/64 à 1/1, pointées | Off | Échos calés au tempo |
| Spread | `spread` | 0 à 100 % | 62 % | D’un rythme net à une nappe |
| Density | `density` | 0 à 100 % | 80 % | Répétitions simples ou traîne lisse |
| Decay | `decay` | 0,2 à 60 s, puis ∞ | 8 s | Temps pour perdre 60 dB |
| Freeze | `freeze` | Non, oui | Non | Traîne tenue, entrée fermée |
| Rate | `mod_rate` | 0,01 à 10 Hz, log | 0,3 Hz | Vitesse du mouvement de hauteur |
| Depth | `mod_depth` | 0 à 50 cents | 8 cents | Ampleur du mouvement |
| Low decay | `low_decay` | 10 à 100 % | 80 % | Durée des graves par rapport à Decay |
| High decay | `high_decay` | 10 à 100 % | 50 % | Durée des aigus par rapport à Decay |
| Low cut | `low_cut` | Off, 20 à 1000 Hz | Off | Retire des graves à l’effet |
| High cut | `high_cut` | 1 à 20 kHz, Off | Off | Retire des aigus à l’effet |
| Width | `width` | 0 à 200 % | 100 % | Du mono à l’image élargie |
| Mix | `mix` | 0 à 100 % | 35 % | Équilibre direct et effet |
| Output | `output` | −24 à +12 dB | 0 dB | Niveau final |
| Bypass | `bypass` | Non, oui | Non | Contournement géré par l’hôte |
| Swirl | `swirl` | 0 à 100 % | 0 % | Le mouvement s’accumule d’un écho à l’autre |
| Sweep | `sweep` | 0 à 100 % | 0 % | Un filtre résonant monte et descend sur l’effet |
| Sweep rate | `sweep_rate` | 0,01 à 10 Hz, log | 0,25 Hz | Vitesse du balayage |
| Resonance | `sweep_res` | 0 à 100 % | 70 % | Acuité du filtre |
| Heat | `heat` | 0 à 100 % | 0 % | La traîne sature, puis s’auto-entretient |
| Shimmer | `shimmer` | 0 à 100 % | 0 % | L’octave au-dessus s’ajoute à la traîne |
| Duck effect | `duck` | 0 à 100 % | 0 % | L’effet s’écarte quand le signal joue |
| Duck dry | `duck_dry` | 0 à 100 % | 0 % | Le son direct s’écarte aussi |
| Duck source | `duck_source` | Input, Sidechain | Input | Qui commande le ducking |
| Threshold | `duck_threshold` | −60 à 0 dB | −18 dB | Niveau à partir duquel l’effet baisse |
| Release | `duck_release` | 10 à 1000 ms, log | 150 ms | Temps de retour de l’effet |

- **Synchronisation.** Si la note dépasse 2 s au tempo courant, sa durée est divisée par deux jusqu’à tenir. Pour Size, une note sous 10 ms est doublée jusqu’à tenir. Sans tempo fourni par l’hôte, ou s’il se perd, 120 BPM s’applique. Un changement fond en 50 ms. L’interface affiche la durée réelle ([ADR 0015](adr/0015-calage-au-tempo.md)).
- **Version des paramètres.** Les 19 premiers identifiants portent un `versionHint` de 1, `swirl` de 2, les trois du balayage de 3, `heat` de 4, `shimmer` de 5, les cinq du ducking de 6. Tout ajout ultérieur prend le numéro suivant, ce qu’exigent les hôtes AU.
- **Effets de caractère.** À leur valeur par défaut, 0, le rendu est identique au bit près à celui d’un moteur qui ne les aurait pas. Decay, Low et High decay et Depth ne sont exacts qu’à 0 ([ADR 0017](adr/0017-caractere.md)).
- **Verrou de Mix.** Cliquer sur le nom verrouille la valeur pendant le parcours des presets. C’est un état d’interface, pas un paramètre.

## Presets d’usine

Six par catégorie : Spaces, Echoes, Swells, Endless. Hors Endless, leurs niveaux se tiennent à 3 LU près et aucun ne dépasse 0 dBFS : sonie BS.1770 de la sortie complète, au Mix du preset, en moyenne sur une caisse claire, une voix et un accord synthétisés.

## Interface

La fenêtre montre dans le temps ce que font les réglages. [La maquette manipulable](ui/mockup.html) fait référence pour les dimensions, les couleurs et les textes.

### Principes

- **La courbe répond aux réglages, pas au son entrant.** Elle affiche la réponse à une impulsion, calculée par le même moteur à basse fréquence. L’axe du temps est dilaté au début, là où se jouent les premiers échos. La courbe montre la bande médiane, entre 250 Hz et 4 kHz, là où Decay s’applique exactement : Low et High decay, les filtres, Depth, Width, Mix et Output ne la changent pas ([ADR 0016](adr/0016-interface.md)).
- **Survoler, c’est comprendre.** Survoler un bouton éclaire sa zone sur la courbe, quand elle existe, et affiche une phrase en bas de la fenêtre.
- **Lecture dans l’ordre du son.** Start, Space, Time, Blend en grand ; Motion, Tone, Level en petit, puis Character et Sweep, puis Ducking sur une dernière rangée ([ADR 0019](adr/0019-ducking.md)).
- **Valeurs toujours visibles.** Aucune n’est cachée derrière un survol.
- **Trois couleurs, trois sens.** Blanc : son direct. Bleu : effet. Orange : état sans fin (Freeze ou Decay infini).

### Mesures

| Élément | Valeur |
| --- | --- |
| Fenêtre à 100 % | 1000 × 752 px |
| Échelle | 75 à 200 %, proportions fixes, mémorisée |
| Fond, courbe, barre d’aide | `#2A2D2F`, `#191B1D`, `#222527` |
| Texte principal, secondaire | `#ECEDEA`, `#A9AFB2` |
| Effet, état sans fin | `#93CBEA`, `#F5A06A` |
| Police | IBM Plex Sans, embarquée (licence OFL) |
| Corps minimal à 100 % | 12 px |

### Gestes

- Glisser verticalement : 180 px parcourent toute la plage. Maj : réglage fin.
- Double-clic : valeur par défaut ; un bouton calé au tempo repasse à Off. Clic sur la valeur : saisie au clavier, avec unité facultative.
- Molette et flèches : pas de 0,5 %, et d’une note sur un bouton calé au tempo. L sur Mix : verrou. Tabulation : parcours dans l’ordre de lecture.
- Clic droit : menu de l’hôte, pour l’automation.
- Chaque contrôle expose nom, valeur et unité aux lecteurs d’écran.

## Qualité

Une machine vérifie les seuils ; vous validez le son. Aucun test ne remplace l’écoute de CONF-18 et de CONF-40.

| Exigence | Seuil | Vérifié par |
| --- | --- | --- |
| Justesse de Decay | 5 % dès 2 s, 12 % en dessous, si Decay ≥ 8 × Size et Spread ≥ 1 % ([ADR 0004](adr/0004-mesure-de-la-duree.md)) | Rendu d’impulsion |
| Justesse de Low et High decay | 15 % à 100 Hz et 10 kHz, dans le domaine de l’[ADR 0005](adr/0005-duree-des-bandes.md) | Rendu d’impulsion filtré |
| Diffusion | À Density 0, l’entrée ressort identique bit à bit ; à 100, l’énergie est conservée à 0,01 dB ([ADR 0006](adr/0006-diffusion-de-l-entree.md)) | Rendu d’impulsion |
| Tenue de Freeze | 0,5 dB sur 60 s | Rendu long |
| Automation sans clic | Pic au-dessus de 5 kHz sous −70 dBFS, sur un sinus à −12 dBFS ([ADR 0009](adr/0009-automation-sans-clic.md)) | Balayage et sauts de chaque paramètre |
| Crête en infini | +6 dBFS avant Output | Bruit à pleine échelle, 10 min |
| Charge sur M4, 48 kHz, 128 échantillons | 5 % d’un cœur performant | Banc de mesure |
| Charge en veille, mêmes conditions | 0,1 % d’un cœur performant, en moyenne ([ADR 0018](adr/0018-veille.md)) | Banc de mesure, scénarios « silent » |
| Réveil | Écart avec un moteur resté éveillé sous −90 dBFS | Test du moteur |
| Mémoire à 192 kHz | 60 Mo par instance | Calcul et mesure |
| Thread audio | Aucune allocation, aucun verrou | Test instrumenté |
| Conformité AU | Aucune erreur | `auval` |
| Conformité VST3 | Niveau 5 au minimum, 10 visé | pluginval |
| Conformité CLAP | Aucune erreur | clap-validator |
| Contraste des textes | 4,5:1 | Calcul sur les couleurs |

Les seuils de charge et de mémoire sont des objectifs : ils n’ont pas été mesurés sur vos Mac.

## Risques et questions ouvertes

| Risque | Signe | Réponse |
| --- | --- | --- |
| Le moteur unique manque de caractère | Écoute de CONF-18 décevante | Essayer une autre boucle avant de toucher à l’interface |
| Grain audible dans la montée | Crépitement sur caisse claire | Passer à 256 prises ou diffuser davantage |
| Résonances métalliques | Tons fixes à Spread élevé | Autre tirage des `u_i`, modulation minimale |
| L’extension CLAP ne suit plus JUCE | La compilation casse après mise à jour | Garder les versions figées |
| L’agent valide un son médiocre | « Tests verts » sans écoute | Écoute humaine obligatoire en fin de J1 et J4 |

- [ ] Avez-vous une licence Blackhole pour CONF-40 ? Sinon, la comparaison se limite à Supermassive, qui est gratuit.

## Sources

Consultées le 19 décembre 2026.

- [Annonce de JUCE 9](https://forum.juce.com/t/juce-9-is-available-now/69175) : licence inchangée, AudioProcessor v2 en cours
- [CLAP et JUCE 9.0.6, projet Overtonium](https://github.com/benjamindehli/overtonium/issues/178) : absence de CLAP natif, état de l’extension
- [Comparaison de JUCE 8, JUCE 9 et iPlug2, projet OpenSourcePedal](https://github.com/ArthurMateus/OpenSourcePedal/pull/20) : double licence de JUCE
- [Licence du SDK VST3](https://steinbergmedia.github.io/vst3_dev_portal/pages/VST+3+Licensing/VST3+License) : MIT depuis la version 3.8
- [Manuel d’Ableton Live 12](https://www.ableton.com/en/live-manual/12/using-plug-ins/) : formats acceptés, lu en extrait
- [Contrôles de Valhalla Supermassive](https://valhalladsp.com/?p=427500) : référence d’usage
- [Manuel d’Eventide Blackhole](https://www.bhphotovideo.com/lit_files/690187.pdf) : référence d’usage, lue en extrait
