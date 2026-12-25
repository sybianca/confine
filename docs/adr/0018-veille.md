# ADR 0018 : veille au silence

Statut : accepté le 25 décembre 2026. Complète CONF-42.

## Contexte

Au silence, le moteur coûtait autant qu’en jeu : 0,7 à 1,8 % d’un cœur par instance.

## Décision

L’effet est sauté quand, pendant une durée plus longue que la somme des mémoires (pre-delay, montée, lignes, soit 8,5 s), tout ce qui suit est resté sous −140 dBFS : l’entrée, les valeurs écrites dans les lignes, l’effet. On surveille la boucle et pas seulement la sortie : avec un Shape inversé à −100, elle sonne sans être entendue.

Il ne dort pas pendant Freeze, pendant la sortie d’un Freeze dans la montée, ni tant qu’un réglage ou le tempo bouge. Une traîne infinie, ou entretenue par Heat, le tient éveillé tant qu’elle sonne.

Le signal direct, Mix, Output et Bypass ne changent pas. Les mémoires ne sont pas effacées. Les phases de la modulation, de Sweep et de Shimmer avancent pendant la veille.

Un signal, un réglage ou un tempo changé réveille l’effet pour le bloc entier.

## Conséquences

- Après une veille, le rendu est le même qu’un moteur resté éveillé à −90 dBFS près, et non au bit près.
- La surveillance ne coûte que lorsque l’entrée se tait.
