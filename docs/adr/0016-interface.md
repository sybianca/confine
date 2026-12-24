# ADR 0016 : interface

Statut : accepté le 24 décembre 2026, J3 (CONF-30 à 38). Précise SPEC.md et la maquette.

## Contexte

La maquette ne montre ni le focus, ni l’état désactivé, ni l’enregistrement d’un preset, et SPEC.md ne dit pas tout du calcul de la courbe.

## Décision

1. **Courbe** : le moteur de `engine/` tourne hors du thread audio, entre 900 et 9600 Hz, 75 000 échantillons au plus (30 000 quand Shape agit). Timbre et Depth sont neutralisés : la courbe montre la bande médiane, où Decay vaut exactement. Avec les bandes par défaut, un rendu toutes bandes meurt plus tôt que le repère (6,8 s mesurées pour 8,1 s). Le repère −60 dB est mesuré sur la courbe. Les barres montrent l’énergie, pas la crête.
2. **Plateaux du timbre** bornés à 0,45 × la fréquence d’échantillonnage : sans effet à partir de 44,1 kHz.
3. **Decay infini avec Shape à −100** : la montée seule est entendue et s’arrête ; « ∞ » reste sur le bouton, la courbe annonce « Stops at ».
4. **Boutons calés au tempo** : 14 crans égaux, un par note ; double-clic : Off. Saisie d’une note : la note ; de millisecondes : la note la plus proche. Sync n’écrit que `*_sync`, les millisecondes sont gardées.
5. **Gestes** : un geste donne un point d’annulation ; une suite de molette ou de flèches se ferme après 400 ms. Maj : 1200 px pour toute la plage.
6. **Annuler et rétablir** : 100 gestes par emplacement A et B. Un changement de Freeze ou de Bypass seul n’est pas un geste. Basculer de A à B non plus.
7. **A et B** : B naît copie de A. Chacun garde son preset et son astérisque. Freeze est commun.
8. **Presets** : fichiers XML `.confinepreset`, dans `~/Library/Audio/Presets/Confine Project/Confine` sur macOS. Charger coupe Freeze, ne touche pas Bypass, et garde Mix s’il est verrouillé.
9. **État de session** : `stateVersion` reste 1. Trois éléments à côté des `PARAM` : `COMPARE` (A et B), `PRESETS` (choix, verrou, et `OTHER` pour l’emplacement caché), `UI` (échelle). Un état refusé les efface.
10. **Ajouts à la maquette** : bouton Rétablir, catégorie User, poignée en traits diagonaux, anneau de focus détaché, désactivé à 40 %.

## Conséquences

- Low et High decay ne se voient pas sur la courbe.
- Pas de menu de l’hôte au clic droit en AU.
- Les plug-ins ouverts à côté ne voient un preset nouveau qu’à l’ouverture de leur liste.
- Annuler le chargement d’un preset rend les valeurs, pas son nom : la barre garde le nouveau, avec un astérisque.
