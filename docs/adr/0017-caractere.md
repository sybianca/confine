# ADR 0017 : effets de caractère

Statut : accepté le 24 décembre 2026, après écoute de maquettes. S’écarte du périmètre initial de SPEC.md (19 paramètres).

## Contexte

À l’écoute, Confine est jugé satisfaisant mais prudent. Quatre pistes ont été retenues : chorus dans la boucle, filtre balayé en sortie, saturation qui s’emballe, shimmer.

## Décision

Des réglages dosables, à 0 par défaut, ajoutés après les 19 premiers avec un `versionHint` supérieur. À 0, le rendu est identique au bit près. Livrés un par story (CONF-45 à 48), puis placés dans la fenêtre (CONF-49).

### Swirl (CONF-45)

La boucle reçoit un mélange de la prise fixe et de la prise en mouvement, celle qu’on entend : `boucle = fixe + Swirl × (mouvante − fixe)`, avec le gain de la ligne. Le mélange n’ajoute jamais de niveau, donc la boucle reste stable. Rate et Depth le pilotent ; à Depth 0, Swirl ne fait rien.

L’[ADR 0010](0010-modulation.md) avait écarté la modulation dans la boucle : la hauteur dérive et la durée change. C’est ici l’effet recherché, à la demande.

### Sweep, Sweep rate, Resonance (CONF-46)

Un passe-bande résonant sur l’effet seul, avant Low cut, High cut, Width et le garde-fou. Sa fréquence suit un sinus : `700 Hz × 2^(2,3 × sin)`, commun aux deux canaux, qui tourne même à Sweep 0. À 100 %, l’effet vaut un quart de lui-même plus le passe-bande à +6 dB. Resonance va de Q 0,7 à 27 (9 à 70 %). Freeze ne l’arrête pas.

Le filtre continue de sonner un instant après le réseau (moins d’une demi-seconde au plus aigu) : la traîne annoncée à l’hôte ne le compte pas. Hors des modes sans fin, un signal fort peut monter de 7 dB à la résonance, sans plafond.

### Heat (CONF-47)

Dans chaque ligne, après les filtres : `boucle = x + Heat × (saturé − x)`, avec `saturé = passe-haut (tanh (5 × 1,35 × x) / 5)`. Les petits signaux gagnent `1 + 0,35 × Heat` par passage, les grands sont retenus : la boucle qui s’emballe se stabilise près de −17 dBFS par ligne. Le passe-haut à 5 Hz empêche une composante continue de grossir.

La traîne est annoncée infinie quand la ligne la plus courte reçoit au moins ce que Decay lui retire. C’est une borne haute : à Density élevée, elle peut s’éteindre tout de même. Sous Bypass, l’entrée d’une boucle qui s’auto-entretient se ferme, comme en Decay infini. Freeze coupe Heat.

### Shimmer (CONF-48)

Dans chaque ligne, après les filtres et avant Heat : deux têtes de lecture croisées sur 60 ms, à vitesse double, donnent l’octave au-dessus. Mélange à puissance constante, choisi à l’écoute (variante B) : la traîne garde sa durée. Deux têtes en phase pouvant ajouter du niveau, le résultat passe par le plafond des lignes, et la part transposée perd ses graves sous 100 Hz. La maquette initiale, à mélange linéaire, explosait à 80 %.

Charge avec les quatre effets au maximum (M4, 24 décembre 2026) : 3,7 % en moyenne au pire cas de `confine-bench`, pour un seuil de 5 %. À 0, rendu identique au bit près.

Pour l’automation de Shimmer, le seuil de clic au-dessus de 5 kHz devient le niveau que le réglage produit à l’arrêt, plus 1 dB : les octaves empilées sont du contenu.

### Dans la fenêtre (CONF-49)

Choisi sur maquettes : une rangée de plus, la fenêtre passant de 1000 × 584 à 1000 × 668. « Character » réunit Swirl, Shimmer et Heat ; « Sweep » réunit Amount, Rate et Resonance, noms affichés seulement : l’hôte et le lecteur d’écran gardent « Sweep », « Sweep rate » et « Resonance ». Rate et Resonance sont grisés tant que Sweep est à 0, mais restent réglables. `docs/ui/mockup.html` et ses captures suivent.

## Conséquences

- Au-dessus de 0, l’écart de hauteur dépasse Depth, les aigus s’usent plus vite (interpolation à chaque passage) et la traîne peut être plus courte que Decay, Decay infini compris.
- Freeze coupe Swirl avec la modulation, en 50 ms.
- Charge (CONF-42, 24 décembre 2026, M4 sur batterie et chargé) : au pire cas de `confine-bench`, avec Swirl, Sweep et Heat, la moyenne passe de 5,2 à 3,3 % d'un cœur, pour un seuil de 5 %. Deux changements : une `tanh` approchée à 1e-4 près, et un seul sinus de modulation par échantillon, dont les 16 lignes tirent le leur. Rendus inchangés à −127 dBFS près ou mieux sur douze réglages, pour un critère de −90.
- La courbe de réponse l’ignore, comme Depth.
