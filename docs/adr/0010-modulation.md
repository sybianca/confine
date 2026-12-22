# ADR 0010 : modulation

Statut : accepté le 22 décembre 2026, après écoute d'une maquette des deux variantes. Précise la règle 9 de SPEC.md.

## Décision

1. **La modulation agit sur la sortie des lignes, hors boucle.** Ce qui tourne dans la boucle reste lu à des retards entiers et fixes. L'écart de hauteur ne se cumule donc pas d'un passage à l'autre, et la durée de la traîne ne change pas.
2. **Un seul sinus à Rate, 16 phases** réparties sur un tour (pas de 7/16 d'une ligne à la suivante).
3. **Excursion** : ±20 ms au plus (crête) et un quart de la ligne. Depth fixe la pente du retard : `1 − 2^(−Depth/1200)`, ce qui donne Depth exactement vers le bas et un peu moins vers le haut.
4. **Interpolation** cubique à quatre points, subie une seule fois.
5. **Pendant qu'on tourne les boutons**, l'excursion et la vitesse évoluent assez lentement pour ne pas dépasser le Depth le plus fort en jeu. Un changement prend de l'ordre d'une seconde.
6. **Depth 0** : une fois l'excursion revenue à zéro, plus aucune lecture interpolée, sortie identique au bit près à celle sans modulation.
7. **Écart réellement obtenu** : `Modulation::achievedCents (depth, rate, taille)`. L'interface (J3) l'affichera ; le texte du paramètre chez l'hôte garde la valeur réglée.

## Écartée : la modulation dans la boucle

Sur la maquette (48 kHz, Depth 8 cents, Size 60 ms, Decay 3 s, rafale à 5 kHz), 71 à 90 % de l'énergie de la traîne sortait de ±Depth, contre 1 à 2 % hors boucle. Les 10 kHz duraient jusqu'à 12 % de moins (Size 60, Decay 8 s, interpolation à 8 points).

## Conséquences

- Les résonances de la boucle restent fixes ; la modulation ne les disperse qu'à l'écoute. À revoir à CONF-18 si la traîne sonne métallique.
- Les critères de position à l'échantillon près (CONF-10, 11, 14, 16) valent à Depth 0. Leurs seuils ne changent pas.
- CONF-21 : Freeze devra effacer la modulation en 50 ms (règle 6 de SPEC.md), plus vite que le retour progressif actuel.
- Temps de calcul sur la machine de développement, 60 s de bruit à 48 kHz : 0,24 s sans modulation, 0,52 s avec (mesure indicative ; le banc est CONF-25).
