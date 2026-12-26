# Recette de la V1 (macOS)

Essais que seuls un hôte, des yeux et des oreilles peuvent juger. Ce que les tests automatiques et les validateurs couvrent n'est pas repris ici.

Pour chaque essai : noter **OK**, **KO** (avec l'hôte, le format et ce qui s'est passé) ou **NT** (non testé). La case R porte sur Reaper, la case L sur Live. « — » : sans objet. Un KO devient une story.

## Préparation

1. Compiler la version à recetter, ce qui l'installe, puis noter le commit (`git rev-parse --short HEAD`).
   ```bash
   cmake --build --preset macos-release
   ```
2. Faire relire les plug-ins par chaque hôte (rescan).
3. **Baisser le volume d'écoute** avant les parties 4 et 5 : l'effet peut atteindre +6 dBFS avant Output.
4. Préparer des sources : caisse claire, voix, accord tenu, un projet musical en cours.
5. Dans Reaper, pour les essais au clavier : activer « Send all keyboard input to plug-in » dans le menu de la fenêtre d'effet.

| Commit | Date | Mac | macOS | Reaper | Live |
| --- | --- | --- | --- | --- | --- |
|2fed36e |2026-12-25 | MacBook Pro 14 pouces, M4, 24Go, nov. 2024|26.6.2 (25G83) | v7.86 | 11.3.43|

## 1. Chargement et session

Dans Reaper, faire les essais 1.1 à 1.4 en **VST3, AU et CLAP**. Dans Live, en VST3 et AU.

| N° | Faire | Attendu | R | L | Story |
| --- | --- | --- | --- | --- | --- |
| 1.1 | Insérer Confine sur une piste stéréo et jouer | La fenêtre s'ouvre, l'effet s'entend, aucun craquement |OK | OK| 02 |
| 1.2 | Insérer sur une source mono | Entrée mono, effet stéréo |OK |OK | 02 |
| 1.3 | Changer plusieurs réglages, choisir des valeurs différentes en A et en B, verrouiller Mix, redimensionner la fenêtre ; enregistrer, quitter l'hôte, rouvrir | Valeurs, A, B, preset, verrou et taille retrouvés |OK |OK | 05, 31, 37 |
| 1.4 | Mix à 0 %, puis Bypass de l'hôte | Son d'origine dans les deux cas, sans retard |OK |OK | 15 |
| 1.5 | Exporter un court son suivi de silence, Decay 8 s | La traîne figure en entier dans l'export |OK | OK| 14 |
| 1.6 | Ouvrir dix instances et jouer (48 kHz, tampon de 128) | Aucun craquement | OK| OK| 25 |

## 2. Fenêtre et gestes

| N° | Faire | Attendu | R | L | Story |
| --- | --- | --- | --- | --- | --- |
| 2.1 | À 100 %, comparer à `docs/ui/default.png` : courbe et boutons d'en-tête surtout | Pas d'écart visible | OK|OK | 31 |
| 2.2 | Redimensionner à 75 puis 200 %, sur l'écran Retina et sur un écran externe | Texte et traits nets, proportions fixes | OK|OK | 30, 31 |
| 2.3 | Regarder un bouton au repos, survolé, glissé, au focus clavier ; puis Rate et Resonance avec Sweep à 0 | Cinq états lisibles ; Rate et Resonance grisés mais réglables | OK| OK| 30, 49 |
| 2.4 | Survoler chaque réglage, puis les parcourir au clavier | Phrase d'aide en bas, zone de la courbe éclairée quand elle existe |OK | OK| 33 |
| 2.5 | Tourner Size, Decay, Shape | La courbe suit sans retard sensible |OK | OK| 32 |
| 2.6 | Cliquer sur une valeur et taper `1.2 s`, `1,2`, `250 ms` sur des réglages adaptés | Valeur prise, avec ou sans unité, virgule ou point |OK |OK | 34 |
| 2.7 | Glisser, Maj + glisser, double-clic, molette, flèches | Réglage, réglage fin, défaut, pas réguliers |OK | OK| 34 |
| 2.8 | Faire un seul glissement, puis annuler **avec l'hôte** | Un seul point d'annulation pour tout le geste |OK |OK | 34 |
| 2.9 | Clic droit sur un bouton (VST3 et CLAP) | Menu d'automation de l'hôte. En AU, pas de menu : c'est connu |OK |OK | 34 |
| 2.10 | Automatiser un réglage depuis l'hôte | Le bouton et la courbe suivent |OK | OK| 05 |
| 2.11 | Parcourir toute la fenêtre avec Tab | Ordre de lecture, aucun contrôle sauté |OK |OK | 38 |
| 2.12 | Activer VoiceOver (Cmd + F5) et parcourir les contrôles | Nom, valeur et unité annoncés partout | OK|OK | 38 |

## 3. Presets, comparaison, annulation

| N° | Faire | Attendu | R | L | Story |
| --- | --- | --- | --- | --- | --- |
| 3.1 | Parcourir les 24 presets avec les flèches **pendant qu'un son joue** | Aucun clic à entendre, aucun saut de volume dangereux | OK| OK| 36, 41 |
| 3.2 | Enregistrer, renommer, supprimer un preset utilisateur ; réessayer avec un nom déjà pris et un nom vide | Messages clairs, confirmation avant suppression et remplacement | OK| OK| 36 |
| 3.3 | Verrouiller Mix (clic sur le nom, ou L), changer de preset | Mix ne bouge pas | OK| OK| 36 |
| 3.4 | Régler A, passer en B, régler, alterner | Chacun garde ses valeurs, son preset et son astérisque |OK |OK | 37 |
| 3.5 | Faire une dizaine de gestes, annuler puis rétablir avec les boutons du plug-in | On revient pas à pas |OK | OK| 37 |

## 4. Tempo et états sans fin

| N° | Faire | Attendu | R | L | Story |
| --- | --- | --- | --- | --- | --- |
| 4.1 | Activer Sync sur Size et Pre-delay, choisir 1/4 pointée à 120 BPM | Note et durée affichées : 750 ms | OK| OK| 24, 31 |
| 4.2 | Changer le tempo pendant la lecture | Les échos suivent, sans clic ni glissement de hauteur |OK |OK | 24 |
| 4.3 | Size sur 1/1 à 60 BPM | La durée affichée est divisée par deux : 2 s | OK|OK | 24 |
| 4.4 | Freeze sur un accord, puis jouer par-dessus pendant au moins une minute ; relâcher | Accord tenu au même niveau, son direct audible, extinction normale au relâchement |OK |OK | 21 |
| 4.5 | Decay à ∞, envoyer un son, **arrêter le transport** | La traîne continue |OK |OK | 22 |
| 4.6 | Partir d'un Decay court, jouer, puis passer à ∞ et arrêter le transport | La traîne continue. Sinon, noter que l'hôte a gardé l'ancienne durée | OK| OK| 22 |
| 4.7 | Decay ∞, empiler des couches plusieurs minutes, au casque à volume bas | Jamais de montée brutale | OK| OK| 23 |
| 4.8 | Regarder Freeze et ∞ ; puis ∞ avec Shape à Reverse 100 | Courbe orange avec « Frozen » ou « ∞ » ; en inversé, le son s'arrête et « ∞ » reste sur le bouton |OK |OK | 35 |
| 4.9 | Enregistrer avec Freeze actif, rouvrir | L'effet est muet tant que Freeze reste actif : c'est connu. Dire si c'est gênant |OK |OK | 21 |

## 5. Écoute

Un seul hôte suffit. Noter une impression, pas seulement OK ou KO.

| N° | Écouter | Question | Avis | Story |
| --- | --- | --- | --- | --- |
| 5.1 | Caisse claire, Density 100, Spread élevé | Résonance métallique, ton fixe ? |Son assez naturel | 13 |
| 5.2 | Caisse claire, Shape de Reverse 100 à Bloom 100 | La montée crépite-t-elle ? |Non | 20 |
| 5.3 | Balayer Size et Spread sur un son tenu | Effet de crans ou de phase acceptable ? |Oui | 16 |
| 5.4 | Swirl de 0 à 100 % avec Depth non nul | Dosage utile sur toute la course ? |Oui | 45 |
| 5.5 | Sweep, Sweep rate, Resonance, jusqu'au maximum | Même question ; le sifflement reste-t-il supportable ? | OK| 46 |
| 5.6 | Heat de 0 à 100 %, en surveillant le niveau | Saturation et emballement maîtrisables ? |L'emballement est très vite génant | 47 |
| 5.7 | Shimmer de 0 à 100 %, sur des sons aigus | Repliement ou grain gênant ? |Le shimmer produit toujours un peu le même son aigu, sans variation | 48 |

## 6. Critères de jalon

| N° | Faire | Attendu | Résultat | Jalon |
| --- | --- | --- | --- | --- |
| 6.1 | Laisser quelqu'un qui ne connaît pas le plug-in l'essayer, puis lui demander ce que fait Spread | Une explication juste, sans aide | En cours mais satisfaisant pour l'instant| J3 |
| 6.2 | Utiliser Confine dans un vrai morceau | Aucune gêne ; sinon, la noter | Très bon| J4 |

## Après la recette

- Reporter les résultats dans `docs/BACKLOG.md`, story par story.
- Mettre à jour « Known limits » dans le `README.md`, en particulier pour Reaper et CLAP.
