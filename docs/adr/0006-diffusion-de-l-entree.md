# ADR 0006 : diffusion de l'entrée

Statut : accepté le 21 décembre 2026, avec le plan de CONF-13. Précise SPEC.md, corrige les valeurs du prototype et complète l'ADR 0003.

## Décision

1. **Quatre passe-tout de Schroeder par canal**, en série, avant le réseau : `v = x − c·d`, `y = d + c·v`. Retards à gauche 0,74, 1,97, 4,03 et 7,97 ms, à droite 0,78, 2,04, 4,15 et 8,12 ms, convertis en échantillons à chaque fréquence.
2. **Coefficient `0,5 × Density`**, lissé sur 20 ms, avec un mélange sec/diffusé à puissance constante : `cos(a)·x + sin(a)·y`, `a = Density × π/2`. Le mélange est continu, donc à Density faible l'entrée n'est pas remplacée par une copie retardée.
3. **Density 0** : l'étage rend l'entrée telle quelle, bit à bit. Il n'ajoute aucun retard (ADR 0003). Ses passe-tout continuent de tourner : les vider causait un clic au redémarrage ([ADR 0009](0009-automation-sans-clic.md)).

## Écart avec le prototype

Le prototype retarde de 3, 8, 16 et 32 ms avec un coefficient de 0,7. La traîne propre de ces passe-tout fait dépasser les seuils de CONF-11 aux Decay courts. Pire écart de la durée à −60 dB (impulsion, Density 100 %, Size 10, 20 et 60 ms, Spread 1, 62 et 100 %, quand Decay ≥ 8 × Size) :

| Decay | Prototype (0,7 ; ×1) | Retenu (0,5 ; ×0,25) |
| --- | --- | --- |
| 0,2 s | +234 % | 9,4 % |
| 0,3 s | +128 % | 5,4 % |
| 0,5 s | +47 % | 4,4 % |
| 1 s | +10 % | 3,0 % |
| 2 s | +3,6 % | 1,3 % |

Les retards ramenés au quart et le coefficient à 0,5 tiennent tous les seuils sans en relâcher un. Les 8,5 à 9,5 % à 0,5 s du prototype (SPEC.md) viennent d'une mesure par pente, écartée par l'ADR 0004.

## Mélange à puissance constante

Un mélange linéaire (`x + w·(y − x)`) faisait chuter le niveau de 3 à 4 dB à Density 50, le signal sec et le signal diffusé étant peu corrélés. Avec le mélange à puissance constante, le RMS des rendus de caisse claire varie de 1,3 dB au plus entre Density 0, 50 et 100 (3,7 dB d'écart au pire avec le mélange linéaire). Sans diffusion, il variait déjà de 1,4 dB, à cause de la matrice.

## Conséquences

- Les trois retards les plus longs sont courts : la diffusion adoucit moins que celle du prototype. C'est à l'écoute de la caisse claire à Density 100 de trancher ; si elle reste métallique, il faudra un autre tirage des retards (SPEC.md, risques) et un nouveau contrôle des durées.
- CONF-14 : le premier son de l'effet arrive à Pre-delay plus la ligne la plus courte, mais la diffusion étale ce premier son sur environ 15 ms à Density 100. Le critère de CONF-14 devra définir l'instant du premier son, par exemple le premier échantillon non nul.
- Mémoire : 4 retards par canal, 8 ms au plus, réservés dans `prepare()`.
