# Backlog

## Jalons

Le moteur passe avant l’interface : jusqu’à J2, l’interface générique de JUCE suffit pour écouter et juger.

| Jalon | Contenu | On passe au suivant quand |
| --- | --- | --- |
| J0 Socle | Compilation, formats, tests, paramètres | Le plug-in muet se charge dans Live (VST3, AU) et Reaper (VST3, AU, CLAP) |
| J1 Moteur | Échos, durée, diffusion, timbre, mouvement | Les mesures passent et une première écoute est validée |
| J2 États extrêmes | Montée, Freeze, infini, tempo | Dix minutes en infini sans dépasser le plafond |
| J3 Interface | Fenêtre complète, courbe, presets | Quelqu’un qui découvre le plug-in explique Spread sans aide |
| J4 Finition | Écoute comparée, presets, performance | Utilisé dans un vrai morceau sans gêne |
| J5 Autres systèmes | Windows et Linux | Les validateurs passent en CI |

Essais manuels du 25 décembre 2026 (commit 2fed36e, Live 11.3.43 et Reaper 7.86) : les trois formats fonctionnent dans Reaper, les réglages produisent des effets distincts, et l’effet est jugé musicalement intéressant. La partie 1 de [la recette](RECETTE.md) est OK dans les deux hôtes ; ses autres parties ne sont pas remplies.

## J0 Socle

- [x] **CONF-01 Compiler les trois formats**

  En tant que développeur, je veux obtenir VST3, AU et CLAP avec une seule commande.
  - Un clone neuf compile avec un preset CMake, en binaire universel arm64 et x86\_64
  - JUCE et clap-juce-extensions sont des sous-modules figés sur un commit
  - Les plug-ins s’installent dans les dossiers utilisateur de macOS, signés localement (*ad hoc*)
- [x] **CONF-02 Se charger dans un hôte**

  En tant que musicien, je veux insérer Confine sur une piste sans qu’il altère le son.
  - La sortie est identique à l’entrée, bit à bit
  - `auval`, pluginval (niveau 5) et clap-validator passent
  - Mono vers stéréo et stéréo vers stéréo sont acceptés
  - Essai manuel : VST3 et AU dans Live, les trois formats dans Reaper
- [x] **CONF-03 Rendre et mesurer hors hôte**

  En tant que développeur, je veux traiter un WAV en ligne de commande pour mesurer et comparer.
  - `confine-render entrée.wav sortie.wav --set decay=8` fonctionne
  - Le rendu est identique d’une exécution à l’autre
  - Le rendu d’une impulsion sort aussi la durée mesurée, la crête et le RMS
- [x] **CONF-04 Vérifier à chaque envoi**

  En tant que développeur, je veux savoir aussitôt si un envoi casse un système.
  - macOS bloque la fusion ; Windows et Linux signalent sans bloquer
  - Les binaires de chaque système sont téléchargeables depuis la CI
  - Vérification manuelle : protection de la branche `main` à activer par le propriétaire ([ci.md](ci.md)), sans elle rien ne bloque la fusion
- [x] **CONF-05 Déclarer les 19 paramètres**

  En tant que musicien, je veux automatiser chaque réglage et retrouver ma session intacte.
  - Identifiants, plages, défauts et textes de valeur conformes aux specs
  - Sauvegarde puis restauration rendent des valeurs identiques
  - Un état corrompu ou d’une version inconnue laisse les valeurs par défaut, sans plantage
- [x] **CONF-06 Publier sous AGPLv3**

  *Préparés à la création du dépôt : `LICENSE`, `THIRD_PARTY.md`, `README.md`. Restent les en-têtes SPDX et les versions définitives.*

  En tant que visiteur du dépôt, je veux savoir ce que j’ai le droit de faire du code.
  - `LICENSE` contient l’AGPLv3, et chaque fichier source porte l’en-tête SPDX
  - `THIRD_PARTY.md` liste JUCE, clap-juce-extensions, le SDK VST3, Catch2 et IBM Plex Sans, avec version et licence
  - Le README, en anglais, précise le statut expérimental et l’absence de lien avec Eventide ou Valhalla DSP

## J1 Moteur

- [x] **CONF-10 Entendre un réseau d’échos**

  En tant que musicien, je veux passer d’un écho rythmique à une nappe avec Size, Spread et Density.
  - À Spread 0 et Density 0, les échos tombent tous les Size, à un échantillon près
  - La matrice de retour conserve l’énergie à 0,0001 près pour toute valeur de Density
  - L’entrée gauche et l’entrée droite donnent des réponses différentes
- [x] **CONF-11 Régler la durée en secondes**

  En tant que musicien, je veux que Decay tienne sa promesse, quelle que soit Size.
  - Si Decay vaut au moins 8 fois Size et Spread au moins 1 % : écart sous 5 % dès 2 s, sous 12 % en dessous ([ADR 0004](adr/0004-mesure-de-la-duree.md))
  - À Spread 0 et Density 0, chaque écho est au niveau attendu à 0,1 dB près
  - À Spread 0 et Density au-delà de 0, aucun écho ne dépasse l'enveloppe de Decay de plus de 0,5 dB
  - Mesure à 44,1, 48, 96 et 192 kHz
- [x] **CONF-12 Écourter les graves et les aigus**

  En tant que mixeur, je veux une longue traîne qui n’encombre pas le bas du spectre.
  - De 25 à 100 %, la durée mesurée à 100 Hz et à 10 kHz suit le réglage à 15 % près, si Decay × réglage ≥ 8 × Size ([ADR 0005](adr/0005-duree-des-bandes.md))
  - Spread au moins 1 % à 10 kHz, au moins 25 % à 100 Hz
  - Aucune combinaison ne fait croître le niveau
- [x] **CONF-13 Adoucir l’attaque par la diffusion**

  En tant que musicien, je veux une traîne lisse quand Density est haute.
  - À Density 0, la diffusion n’ajoute aucune réponse audible : coefficient nul, étage contourné, entrée rendue identique bit à bit ([ADR 0006](adr/0006-diffusion-de-l-entree.md))
  - À Density 100, l’étage conserve l’énergie à 0,01 dB près, et les critères de durée de CONF-11 et CONF-12 tiennent avec la diffusion
  - Un balayage de Density de 0 à 100 et retour en 1 s ne crée pas de clic
  - À Density 100, aucune résonance métallique à l’écoute d’une caisse claire (vérification manuelle)
- [x] **CONF-14 Décaler le départ**

  En tant que mixeur, je veux laisser passer la voix avant l’effet.
  - Le premier son de l’effet arrive à Pre-delay plus la ligne la plus courte, à un échantillon près ([ADR 0003](adr/0003-reseau-d-echos.md))
  - Le son direct n’est jamais retardé, et la latence annoncée est nulle
  - Changer Pre-delay pendant la lecture ne crée pas de clic et ne fait pas glisser la hauteur ([ADR 0007](adr/0007-pre-delai.md))
- [x] **CONF-15 Doser l’effet dans le mixage**

  En tant que mixeur, je veux filtrer, élargir et mélanger l’effet.
  - Mix à 0 % rend l’entrée intacte, à 100 % l’effet seul
  - Width à 0 % donne deux canaux identiques pour l’effet
  - Output règle le niveau final de −24 à +12 dB
  - Low cut et High cut n’agissent que sur l’effet, et Off les retire du calcul ([ADR 0008](adr/0008-timbre-largeur-et-niveau.md))
- [x] **CONF-16 Tourner les boutons sans clic**

  En tant que musicien, je veux automatiser tout réglage en pleine lecture.
  - Un balayage complet en 1 s de chaque paramètre, sur un sinus, ne crée pas de discontinuité
  - Size et Spread changent en fondu de 50 ms, sans glissement de hauteur ([ADR 0009](adr/0009-automation-sans-clic.md))
- [x] **CONF-17 Faire bouger la traîne**

  En tant que musicien, je veux animer la traîne sans la désaccorder par surprise.
  - L’écart de hauteur mesuré ne dépasse jamais Depth ([ADR 0010](adr/0010-modulation.md))
  - Les 16 lignes ont des phases différentes
  - Depth à 0 coupe totalement la modulation
- [x] **CONF-18 Première écoute**

  En tant que responsable du projet, je veux juger le moteur avant d’aller plus loin.
  - Six sources rendues : caisse claire, voix, guitare, piano, synthé tenu, mix complet
  - Pour chacune : pièce courte, échos, nappe longue
  - Vos remarques deviennent des stories
  - Écoute du 22 décembre 2026 sur six sources synthétisées (`scripts/render_listening.py`) : rien à corriger

## J2 États extrêmes

- [x] **CONF-20 Faire monter le son (Shape)**

  En tant que musicien, je veux une traîne qui enfle, puis s’arrête ou s’éteint.
  - À −100, le niveau monte sur `min(Decay, 4 s)`, puis chute de 40 dB en moins de 600 ms
  - À +60, le maximum arrive après la montée, puis la traîne suit Decay
  - Passer de −100 à +100 en 2 s ne produit ni clic ni saut de niveau
  - Grain des 128 prises acceptable sur une caisse claire (vérification manuelle)
  - Maquette écoutée le 24 décembre 2026 : 128 prises retenues ([ADR 0011](adr/0011-montee.md))
- [x] **CONF-21 Geler la traîne (Freeze)**

  En tant que musicien, je veux tenir un accord indéfiniment et jouer par-dessus.
  - Le niveau varie de moins de 0,5 dB en 60 s, pour Spread d'au moins 1 % ([ADR 0012](adr/0012-freeze.md))
  - L’entrée ne modifie plus la traîne, mais le son direct passe toujours
  - Relâcher Freeze fait repartir l’extinction selon Decay
- [x] **CONF-22 Empiler sans fin (Decay infini)**

  En tant que musicien, je veux ajouter des couches qui ne s’éteignent jamais.
  - Dix minutes de bruit à pleine échelle ne produisent aucune valeur invalide
  - La durée de traîne annoncée à l’hôte est infinie, et la traîne continue dans Live et Reaper une fois la lecture arrêtée (essai manuel)
- [x] **CONF-23 Plafonner le niveau en infini**

  En tant que musicien au casque, je veux être protégé d’une montée brutale.
  - Même essai : crête de l’effet sous +6 dBFS avant Output (le prototype atteint +12,7)
  - Hors de ce mode, un signal à −12 dBFS n’est pas coloré : distorsion sous 0,1 %
  - La méthode choisie est consignée dans `docs/adr/`
- [x] **CONF-24 Caler au tempo**

  En tant que musicien, je veux des échos en noires pointées.
  - Pre-delay et Size suivent un changement de tempo en lecture
  - Une note trop longue est divisée par deux, et la durée réelle est affichée
  - Sans tempo fourni par l’hôte, 120 BPM s’applique
  - La durée réelle est donnée par le moteur et testée ; son affichage est reporté à J3, CONF-31 ([ADR 0015](adr/0015-calage-au-tempo.md))
- [x] **CONF-25 Garantir le temps réel**

  En tant que musicien, je veux pouvoir ouvrir dix instances sans craquement.
  - Aucune allocation ni verrou dans `processBlock`, contrôlé par un test automatique
  - Blocs de 1 à 4096 échantillons, taille variable comprise
  - Sur M4, à 48 kHz et 128 échantillons : moins de 5 % d’un cœur performant
  - Moyenne mesurée par `tools/confine-bench`, hors CI : 3,3 % au pire cas, sur batterie et machine chargée ([ADR 0014](adr/0014-temps-reel.md))

## J3 Interface

- [x] **CONF-30 Dessiner les contrôles**

  En tant que musicien, je veux lire chaque valeur d’un coup d’œil.
  - Grand bouton, petit bouton, interrupteur et bouton Sync conformes à la maquette
  - États repos, survol, glissement, focus clavier et désactivé
  - Vérification manuelle : aspect à 100 % et sur Retina, focus et désactivé à l’œil
- [x] **CONF-31 Composer la fenêtre**

  En tant que musicien, je veux la taille qui convient à mon écran.
  - Comparaison avec `docs/ui/` à 100 % : positions à 2 px près
  - Nette de 75 à 200 %, sur écran Retina et externe
  - La taille est retrouvée à la réouverture
  - Pre-delay et Size calés affichent leur durée réelle (reporté de CONF-24) ; les 14 notes de SPEC.md sont proposées
  - Vérification manuelle : courbe et boutons d’en-tête comparés à l’œil, netteté et taille retrouvée dans Live et Reaper ([ADR 0016](adr/0016-interface.md))
- [x] **CONF-32 Tracer la réponse**

  En tant que musicien, je veux voir la forme de la traîne avant de l’entendre.
  - Calcul hors du thread audio, avec le code de `engine/` à basse fréquence
  - Mise à jour en moins de 50 ms après un geste
  - Le repère −60 dB correspond à la durée mesurée à 5 % près
  - Vérification manuelle : délai du geste à l’image (le test s’arrête au résultat calculé)
- [x] **CONF-33 Expliquer chaque réglage**

  En tant que débutant, je veux comprendre un bouton sans ouvrir de manuel.
  - Survol et focus clavier éclairent la zone concernée et affichent la phrase d’aide
  - Les textes viennent tous de `ui/Strings.h`
  - Vérification manuelle : survol et focus dans un hôte
- [x] **CONF-34 Régler avec précision**

  En tant que mixeur, je veux taper « 1.2 s » ou affiner à la souris.
  - Saisie acceptée avec ou sans unité, virgule ou point
  - Maj, double-clic, molette et flèches conformes aux specs
  - Un geste produit un seul point d’annulation dans l’hôte
  - Vérification manuelle : un seul point d’annulation dans Live et Reaper, clic droit (absent en AU)
- [x] **CONF-35 Signaler les états sans fin**

  En tant que musicien, je veux savoir pourquoi le son ne s’arrête pas.
  - Freeze et Decay infini passent la courbe en orange
  - Le texte « Frozen » ou « ∞ » accompagne toujours la couleur
  - Avec Decay infini et Shape −100, « ∞ » reste sur le bouton : le son s’arrête
- [x] **CONF-36 Parcourir les presets**

  En tant que musicien, je veux essayer des ambiances rapidement.
  - Catégories, liste, flèches précédent et suivant
  - Enregistrer, renommer et supprimer un preset utilisateur
  - Le verrou de Mix conserve la valeur
  - Vérification manuelle : clics en changeant de preset pendant qu’un son joue
- [x] **CONF-37 Comparer et revenir en arrière**

  En tant que mixeur, je veux comparer deux réglages.
  - A et B sont sauvegardés avec la session
  - Annuler et rétablir couvrent au moins 50 gestes
  - Vérification manuelle : A et B retrouvés après rechargement du projet
- [x] **CONF-38 Utiliser sans souris**

  En tant qu’utilisateur de VoiceOver, je veux accéder à tous les réglages.
  - Ordre de tabulation identique à l’ordre de lecture
  - Nom, valeur et unité annoncés pour chaque contrôle
  - Vérification manuelle : VoiceOver et ordre de tabulation dans Live et Reaper

## J4 Finition

- [x] **CONF-40 Comparer aux références**

  En tant que responsable du projet, je veux situer Confine face à Supermassive et, si vous l’avez, Blackhole.
  - Mêmes sources, niveaux alignés à 0,5 dB, écoute à l’aveugle
  - Trois forces et trois faiblesses notées ; les faiblesses deviennent des stories
  - Écoute à l’aveugle du 24 décembre 2026, Supermassive et Blackhole, un auditeur, neuf séries classées : tout est jugé très acceptable, et proche entre les trois. Ce sont des impressions, pas une mesure
  - Forces d’après le classement : nappes longues, voix. Faiblesse retenue à l’écoute : la pièce courte, très proche de Blackhole
  - Clos d’un commun accord sans les trois forces et trois faiblesses : on cherche un effet créatif, pas la fidélité à une référence
  - Outils : `scripts/compare_references.py` et `scripts/au_render.swift` ; les rendus restent hors du dépôt

- [x] **CONF-41 Livrer 24 presets**

  En tant que musicien, je veux un point de départ utile dans chaque famille.
  - Six par catégorie : Spaces, Echoes, Swells, Endless
  - Niveaux perçus à 3 LU près, hors Endless
  - Noms et réglages originaux
- [x] **CONF-42 Réduire la charge**

  En tant que musicien, je veux garder des ressources pour le reste.
  - Profilage avant toute optimisation
  - Rendu inchangé à −90 dB près
  - Charge quasi nulle quand l’entrée et la traîne sont silencieuses

  Troisième critère tenu le 25 décembre 2026 par la veille ([ADR 0018](adr/0018-veille.md)) : 0,08 % d’un cœur au silence, charge en jeu inchangée.
- [x] **CONF-43 Documenter**

  En tant que futur lecteur du dépôt, je veux compiler et comprendre le moteur.
  - README : compilation, installation, limites connues
  - Une page sur le moteur, avec schéma et formules
- [ ] **CONF-44 Retravailler la pièce courte**

  En tant que musicien, je veux une pièce courte aussi convaincante que les nappes.
  - Plan et variantes à écouter avant tout changement du moteur
  - Vérification manuelle : écoute comparée à la version actuelle

  Abandonnée le 25 décembre 2026 : trois variantes écoutées, gain jugé trop faible pour un réglage de plus. La pièce actuelle reste.

## J4 bis Caractère

Retenu à l’écoute de maquettes le 24 décembre 2026 ([ADR 0017](adr/0017-caractere.md)). Passe avant CONF-41.

- [x] **CONF-45 Faire tourbillonner la traîne (Swirl)**

  En tant que musicien, je veux un mouvement qui s’accumule et s’affirme.
  - À 0, rendu identique au bit près à la version précédente
  - À 100, le mouvement de hauteur dépasse nettement Depth dans la traîne
  - Crête sous +6 dBFS en infini, niveau tenu à 0,5 dB sous Freeze, automation sans clic
  - Vérification manuelle : écoute du dosage

- [x] **CONF-46 Balayer un filtre résonant (Sweep, Sweep rate, Resonance)**

  En tant que musicien, je veux un filtre qui vit sur la traîne.
  - À 0, rendu identique au bit près ; sur l’effet seul ; crête sous +6 dBFS en infini ; automation sans clic
  - Vérification manuelle : écoute

- [x] **CONF-47 Chauffer la boucle (Heat)**

  En tant que musicien, je veux que la traîne sature et s’emballe.
  - À 0, rendu inchangé ; crête sous +6 dBFS à tout réglage sur 10 minutes ; traîne annoncée infinie dès l’auto-entretien
  - Vérification manuelle : écoute

- [x] **CONF-48 Monter à l’octave (Shimmer)**

  En tant que musicien, je veux une traîne qui s’élève.
  - À 0, rendu inchangé ; charge sous 5 % d’un cœur ; aucune valeur invalide
  - Vérification manuelle : écoute, repliement compris

- [x] **CONF-49 Placer les réglages dans la fenêtre**

  En tant que musicien, je veux doser le caractère sans passer par l’hôte.
  - Variantes d’interface choisies à l’œil avant de coder
  - Nom, aide, clavier et lecteur d’écran comme les autres réglages

## J4 ter Ducking

Demandé le 26 décembre 2026 ([ADR 0019](adr/0019-ducking.md)).

- [x] **CONF-60 Baisser l’effet (moteur)**

  En tant que mixeur, je veux que la traîne s’écarte quand le son joue, puis remonte.
  - À Duck 0, rendu identique au bit près
  - À 100 %, l’effet baisse de 24 dB à 0,5 dB près, 6 dB au-dessus du seuil ; sous le seuil, il ne change pas
  - Le son direct n’est jamais touché
  - Retour complet en Release, à 10 % et 20 ms près ; baisse complète en moins de 15 ms
  - La commande vient de l’entrée ou du side-chain ; un side-chain absent ne baisse rien
  - Automation de Duck, Source et Threshold sans clic
  - Les quatre paramètres sont automatisables et sauvegardés ; une ancienne session garde Duck à 0
  - Vérification manuelle : écoute du dosage

- [x] **CONF-61 Brancher un side-chain**

  En tant que musicien, je veux que le kick creuse ma nappe.
  - Bus side-chain mono ou stéréo, facultatif, désactivé par défaut
  - Entrée principale mono avec side-chain : les deux ne se mélangent jamais
  - Ni allocation ni verrou dans `processBlock` avec le side-chain
  - `auval`, pluginval et clap-validator passent
  - Vérification manuelle : routage dans Live (VST3, AU) et Reaper (VST3, AU, CLAP)

- [x] **CONF-62 Placer le ducking dans la fenêtre**

  En tant que musicien, je veux doser le ducking sans passer par l’hôte.
  - Variantes d’interface choisies à l’œil avant de coder
  - Nom, aide, clavier et lecteur d’écran comme les autres réglages
  - Vérification manuelle : aspect, survol, clavier et VoiceOver dans Live et Reaper

Retour du premier essai, le 26 décembre 2026 : retour trop lent, effet à peine audible à Mix léger.

- [x] **CONF-63 Revenir plus vite**

  En tant que musicien, je veux que l’effet remonte entre deux coups de kick.
  - Release de 10 à 1000 ms, 150 ms par défaut ; Threshold à −18 dB par défaut
  - Retour complet en Release, à 10 % et 20 ms près, dès 10 ms
  - Une commande à 50 Hz ne fait pas trembler la baisse au Release minimal
  - Vérification manuelle : écoute

- [x] **CONF-64 Baisser aussi le son direct**

  En tant que musicien, je veux un pompage qui s’entende même à Mix léger.
  - À Duck dry 0, le son direct est intact au bit près
  - À 100 % sur les deux, toute la sortie baisse de 24 dB à 0,5 dB près, quel que soit Mix
  - Bypass rend le son intact ; automation sans clic
  - Le réglage est dans la fenêtre, nommé « Dry », à côté de « Effect »
  - Vérification manuelle : écoute du pompage

- [x] **CONF-65 Voir la réduction**

  En tant que musicien, je veux voir quand et de combien le ducking baisse le son.
  - Un témoin à droite de Release affiche la plus forte des deux baisses, en barre et en dB
  - Il monte aussitôt, retombe en 0,3 s, et `processBlock` n’alloue ni ne verrouille
  - Vérification manuelle : lisibilité pendant la lecture dans Live et Reaper, VoiceOver

## J4 quater Caractère repris

Retours de la recette du 26 décembre 2026 ([ADR 0020](adr/0020-caractere-repris.md)).

- [x] **CONF-70 Ne monter qu’une fois (Shimmer)**

  En tant que musicien, je veux une octave qui suit ce que je joue, et non un même aigu pour tout.
  - À 0, rendu inchangé ; rien à deux octaves au-dessus d’un son pur
  - Automation sans clic, plafond en infini tenu
  - Maquettes écoutées le 26 décembre 2026 : une seule transposition, à l’entrée, retenue nettement

- [x] **CONF-71 Doser la chauffe (Heat)**

  En tant que musicien, je veux saturer la traîne sans qu’elle s’emballe aussitôt.
  - À 0, rendu inchangé ; jusqu’à 75 %, la traîne s’éteint ; auto-entretien près du maximum, au même point à toute Size
  - En Decay infini, la traîne ne faiblit pas ; crête sous +6 dBFS ; automation sans clic
  - Vérification manuelle : écoute, dont « Low furnace » et Decay infini

## J5 Windows et Linux, au mieux

- [ ] **CONF-50 Windows**

  En tant que musicien sous Windows, je veux un VST3 et un CLAP qui se chargent.
  - pluginval et clap-validator passent en CI
  - Un essai manuel dans Live et Reaper, ou la mention « non testé » dans le README
- [ ] **CONF-51 Linux**

  En tant que musicien sous Linux, je veux un VST3 et un CLAP qui se chargent.
  - Compilation sur Ubuntu LTS, validateurs en CI sous affichage virtuel
  - Un essai manuel dans Reaper ou Bitwig, ou la mention « non testé »
- [ ] **CONF-52 Sessions compatibles**

  En tant que musicien, je veux ouvrir ailleurs un preset créé sur Mac.
  - Un même fichier de preset donne les mêmes valeurs sur les trois systèmes
  - Les rendus diffèrent de moins de −80 dB

## Après la V1

À trier après la comparaison de CONF-40, selon ce qui manque vraiment.

- Structures de boucle supplémentaires, choisies par un sélecteur
- Poignées déplaçables directement sur la courbe
- Interface en français
- Modulation CLAP par note ou non destructive, si l’hôte la propose
