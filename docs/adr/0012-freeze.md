# ADR 0012 : Freeze

Statut : accepté le 24 décembre 2026, avec le plan de CONF-21. Précise la règle 6 de SPEC.md.

## Décision

1. **Deux portes, en 50 ms** : à l'entrée de l'effet, avant le pré-délai, et à l'injection dans les lignes, après la diffusion. Sans la seconde, le pré-délai (2 s) et la montée (4 s) rempliraient encore la boucle après l'appui.
2. **Boucle sans perte** : gains à 1 et plateaux à 0 dB, en 50 ms. Au relâchement, ils reviennent en 50 ms et la traîne s'éteint selon Decay.
3. **Modulation effacée par un fondu** de 50 ms entre la prise modulée et la prise entière. Ramener l'excursion à zéro aussi vite ferait glisser la hauteur.
4. **Size et Spread attendent le relâchement** : changés pendant le gel, ils feraient perdre jusqu'à 1,4 dB.
5. **Shape négatif** : pendant le gel, le réseau est entendu en entier, sinon Freeze à −100 ne tiendrait que du silence. Au relâchement, sa part revient en une durée Decay.
6. **Traîne annoncée à l'hôte** : infinie. Le CLAP compte en échantillons et arrondit l'infini à 0 : le plug-in y renvoie `INT32_MAX` échantillons.

## Seuils

- Tenue : 0,5 dB sur 60 s en fenêtres d'une seconde, à partir d'une seconde après Freeze (après la montée à Shape négatif), pour Spread d'au moins 1 %.
- 50 ms après Freeze : effet identique au bit près, que l'entrée joue ou non, et avec ou sans Depth.
- Relâchement : durée à −60 dB égale à Decay à 5 % près.

## Limites connues

- **Spread 0** : la tenue n'est pas garantie. Les 16 lignes sont égales, et la matrice fait sortir l'énergie de ce que la sortie capte : à Density 10, jusqu'à 37 dB d'écart en fenêtres de 2 s ([ADR 0004](0004-mesure-de-la-duree.md)). Density 0 tient.
- Une session rouverte avec Freeze actif a une boucle vide et une entrée fermée : l'effet est muet.
- Pendant le retour d'un Shape négatif, ce qu'on joue s'entend aussi par le réseau.
