# ADR 0013 : Decay infini et plafond

Statut : accepté le 24 décembre 2026, avec les plans de CONF-22 et CONF-23. Précise la règle 7 de SPEC.md.

## Decay infini (CONF-22)

1. **À partir de 59,5 s**, les gains de boucle valent exactement 1 et les plateaux 0 dB : Low et High decay n'ont plus d'effet. L'entrée reste ouverte et la modulation continue.
2. **Bypass** ferme l'injection dans les lignes : la boucle n'absorbe pas ce qu'on joue pendant le contournement.
3. **Shape −100** : seule la montée sort. La traîne annoncée reste finie, et la boucle se remplit sans être entendue.
4. **Traîne annoncée à l'hôte** : infinie, sauf à Shape −100. En CLAP, `INT32_MAX` échantillons ([ADR 0012](0012-freeze.md)).

Seuil : après 2 s de bruit à −12 dBFS, moins de 1 dB de perte entre 10–20 s et 60–70 s.

## Limites connues

- L'hôte n'est pas prévenu quand la traîne annoncée change ; certains peuvent la mémoriser (essai manuel).
