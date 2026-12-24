# ADR 0011 : montée (Shape)

Statut : accepté le 24 décembre 2026, après écoute d'une maquette. Précise la règle 5 de SPEC.md.

## Décision

1. **128 prises par canal** sur l'entrée de l'effet, après le pré-délai : une par tranche de la montée, décalée et signée par un tirage fixe. Longueur : `min(Decay, 4 s)`. Énergie totale de 1 par canal.
2. **Alimentation du réseau** : de |Shape| 2 à 50, fondu à puissance constante de l'entrée directe vers la montée. Sous 2, la sortie est identique au bit près.
3. **Pente** : l'enveloppe monte de 24 dB jusqu'à |Shape| 50, puis de plus en plus, jusqu'à 48 dB à 100. Dans le prototype, +50, +60 et +100 donnaient le même son.
4. **Shape négatif** : la sortie passe du réseau à la montée, à puissance constante, sur toute la course. La montée entendue a sa propre diffusion : reprise après celle du réseau, elle laisserait passer l'entrée directe, sans retard, entre |Shape| 2 et 50. À −100, Low et High decay, Rate et Depth ne s'entendent plus ; Size et Spread n'agissent plus que sur le niveau (point 5).
5. **Niveau de la montée entendue en direct** : il suit celui du réseau sur un bruit stationnaire, estimé à `0,75 × Decay / (6,9 × somme des longueurs)`, borné de −12 à +3 dB. Size et Spread changent donc aussi le niveau à −100 : environ 15 dB de Size 10 à 2000 ms à Decay 8 s.
6. **Changements en lecture** : Shape est lissé sur 20 ms ; un Decay qui déplace les prises fond en 50 ms entre les anciennes et les nouvelles.
7. **Traîne annoncée à l'hôte** : Pre-delay + durée du réseau au centre, Pre-delay + montée + durée du réseau ailleurs, Pre-delay + montée + 0,1 s à −100. La durée du réseau vaut Decay + Size + 120 ms : Decay ne compte qu’une fois le premier passage sorti. Le premier écho sort avant atténuation. Aux 100 ms de diffusion s’ajoutent les 20 ms d’excursion maximale de la modulation. Ce délai ne change que la durée annoncée.

## Écartées, à l'écoute ou à la mesure

- 256 prises, ou une diffusion supplémentaire avant le réseau : pas retenues à l'écoute.
- Enveloppe linéaire en amplitude : montée moins marquée.
- Montée dont la longueur suit |Shape| : à +60, le maximum arrivait avant `min(Decay, 4 s)`.
- Niveau fixe de −4,5 dB : de +3,7 à −5,2 dB d'écart avec le départ direct selon Decay, contre −2,6 à +0,2 dB.

## Limites connues

- Aux réglages extrêmes, le niveau à −100 s'écarte de celui du centre : plus de 10 dB à Decay 60 s et Size 10 ms (borne de +3 dB), 5 dB à Decay 8 s et Size 10 ms.
- La montée garde les canaux séparés : à −100, une source à gauche ne sort qu'à gauche, alors que le réseau la répartit.

## Seuils

Mesurés à 48 kHz (44,1 et 192 kHz pour la durée de la montée).

- À −100 : énergie croissante sur huit tranches de la montée ; fenêtre de 50 ms, 550 ms après elle, au moins 40 dB sous la plus forte.
- À +60 : fenêtre de 100 ms la plus forte entre 90 % de la montée et 0,3 s après ; ensuite, durée à −60 dB égale à Decay à 5 % près.
- Bruit stationnaire : niveaux à −100, −50, 0, +50 et +100 à moins de 3 dB les uns des autres ; pendant un balayage de −100 à +100 en 2 s, fenêtres de 100 ms à 1,5 dB au plus de cet intervalle et à 3 dB au plus l'une de l'autre.
- Clics : critères de l'ADR 0009, aussi en automatisant Decay et Pre-delay à ±100.
