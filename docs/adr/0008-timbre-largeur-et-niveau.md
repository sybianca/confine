# ADR 0008 : timbre, largeur et niveau de l'effet

Statut : accepté le 22 décembre 2026, avec le plan de CONF-15. Précise SPEC.md.

## Décision

1. **Chaîne de l'effet** : réseau, Low cut, High cut, Width, Mix (ADR 0003), Output. Les filtres sont hors de la boucle : la durée de la traîne ne change pas.
2. **Low cut et High cut** : Butterworth du second ordre, 12 dB par octave, −3 dB à la fréquence réglée. Off (ADR 0002) retire le filtre du calcul. La fréquence est lissée en octaves sur 20 ms ; le passage de ou vers Off est un fondu de 20 ms. Écartées : 6 dB par octave, trop douce contre l'encombrement des graves ; 24 dB, deux fois plus de calcul.
3. **Width** : mid/side simple, `M ± Width × S`. La somme mono ne change jamais. À 100 %, les échantillons ne sont pas touchés. Écartée : la compensation du niveau, qui ferait varier le niveau mono avec Width.
4. **Output** : dernier gain, sur le son direct comme sur l'effet, lissé sur 20 ms. « Mix à 0 % rend l'entrée intacte » vaut à Output 0 dB.
5. **Output en Bypass** : ramené à 0 dB par la même rampe, pour que le contournement reste bit à bit.
6. **0 dB exact** : un écart de moins de 0,001 dB vaut 0 dB. Un hôte rend le défaut, passé par un flottant normalisé, à 0,0000007 dB près.

## Mesures et seuils

- Réponse des filtres : rapport des spectres de la réponse impulsionnelle avec et sans filtre, de 44,1 à 192 kHz. −3 dB ± 0,5 à la fréquence réglée, −12,3 dB ± 1 une octave au-delà, moins de 0,1 dB d'écart à trois octaves du côté conservé.
- Le seuil d'une octave est mesuré avec High cut à 1 et 2 kHz. Près de Nyquist la pente est plus raide (−13,7 dB pour High cut 4 kHz à 44,1 kHz, d'après le calcul).
- Clics : saut maximal pendant le changement au plus égal à 1,5 fois celui des deux réglages tenus, plus 0,002, en balayage d'une seconde et en sauts francs.

## Conséquences

- Sur un effet décorrélé, Width 0 baisse le niveau d'environ 3 dB et Width 200 le monte d'environ 4 dB (calcul).
- Output peut dépasser 0 dBFS : il n'y a pas de limiteur. Le plafond de CONF-23 s'applique avant lui.
