# ADR 0020 : Shimmer et Heat repris après la recette

Statut : accepté le 26 décembre 2026, après écoute de maquettes. Remplace les sections Shimmer et Heat de l’[ADR 0017](0017-caractere.md).

## Shimmer (CONF-70)

À la recette, Shimmer « produit toujours un peu le même son aigu ». Il retransposait à chaque passage dans la boucle : au réglage 70 %, tout finissait vers 11 kHz, quelle que soit la note.

**Décision.** La transposition sort de la boucle. L’octave au-dessus est ajoutée une seule fois à ce qui entre dans le réseau, après la diffusion, avec une paire de têtes par canal. Mêmes têtes, même fenêtre de 60 ms, même mélange à puissance constante, même passe-haut à 100 Hz sur la part transposée. Le plafond doux de la part mélangée disparaît : hors boucle, rien ne s’accumule.

Variantes écartées à l’écoute : part transposée filtrée à 4 kHz dans la boucle ; une moitié des lignes montant, l’autre descendant.

## Conséquences

- La traîne ne monte plus d’octave en octave : le preset « Ladder of light » change de description, pas de réglages.
- À Shape −100, la montée seule est entendue et Shimmer n’agit pas, comme avant.
- À 0, rendu identique au bit près. Le garde-fou de l’effet reste actif dès que Shimmer dépasse 0.
