# ADR 0020 : Shimmer et Heat repris après la recette

Statut : accepté le 26 décembre 2026, après écoute de maquettes. Remplace les sections Shimmer et Heat de l’[ADR 0017](0017-caractere.md).

## Shimmer (CONF-70)

À la recette, Shimmer « produit toujours un peu le même son aigu ». Il retransposait à chaque passage dans la boucle : au réglage 70 %, tout finissait vers 11 kHz, quelle que soit la note.

**Décision.** La transposition sort de la boucle. L’octave au-dessus est ajoutée une seule fois à ce qui entre dans le réseau, après la diffusion, avec une paire de têtes par canal. Mêmes têtes, même fenêtre de 60 ms, même mélange à puissance constante, même passe-haut à 100 Hz sur la part transposée. Le plafond doux de la part mélangée disparaît : hors boucle, rien ne s’accumule.

Variantes écartées à l’écoute : part transposée filtrée à 4 kHz dans la boucle ; une moitié des lignes montant, l’autre descendant.

## Heat (CONF-71)

À la recette, Heat « n’est pas utilisable » : l’emballement gêne très vite. Le gain par passage (2,6 dB au plus) ne tenait pas compte de ce que Decay retire : aux réglages par défaut, la traîne ne s’éteignait plus entre 25 et 40 %.

**Décision.**

1. Le gain rendu est une part de la perte de la ligne : de 0 à 0,8 jusqu’à 90 % du bouton, puis jusqu’à 1,3. La traîne s’auto-entretient vers 94 %, quels que soient Size et Decay. Il est borné à 12 dB par passage : avec un Decay très court face à Size, la traîne s’éteint même à 100 %.
2. Saturation plus forte (`tanh(20 x) / 20`), dosée par la racine du réglage.
3. En Decay infini, gain de `1 + 0,35 × Heat` : sans lui, le saturateur usait la traîne, de 5 à 6 dB en 50 s.

Maquettes écoutées : l’auditeur distingue mal les trois variantes et penche pour la plus saturée (C). Le point 3 n’était pas dans la maquette.

## Conséquences

- La traîne ne monte plus d’octave en octave : le preset « Ladder of light » change de description, pas de réglages.
- À Shape −100, la montée seule est entendue et Shimmer n’agit pas, comme avant.
- À 0, rendu identique au bit près. Le garde-fou de l’effet reste actif dès que Shimmer dépasse 0.
- Le niveau où la traîne entretenue se stabilise baisse d’environ 10 dB. Le preset « Low furnace » est plus discret une fois le son arrêté : à réécouter.
- Les presets « Deep cellar », « Worn tape » et « Low furnace » gardent leurs réglages ; leur rendu change.
