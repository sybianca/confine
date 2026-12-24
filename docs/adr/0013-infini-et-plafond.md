# ADR 0013 : Decay infini et plafond

Statut : accepté le 24 décembre 2026, avec les plans de CONF-22 et CONF-23. Précise la règle 7 de SPEC.md.

## Decay infini (CONF-22)

1. **À partir de 59,5 s**, les gains de boucle valent exactement 1 et les plateaux 0 dB : Low et High decay n'ont plus d'effet. L'entrée reste ouverte et la modulation continue.
2. **Bypass** ferme l'injection dans les lignes : la boucle n'absorbe pas ce qu'on joue pendant le contournement. L'entrée de l'effet, avant le pré-délai, se ferme aussi : sinon un long Pre-delay ou la montée livrerait ce matériau aux lignes après coup.
3. **Shape −100** : seule la montée sort. La traîne annoncée reste finie, et la boucle se remplit sans être entendue.
4. **Traîne annoncée à l'hôte** : infinie, sauf à Shape −100. En CLAP, `INT32_MAX` échantillons ([ADR 0012](0012-freeze.md)).

Seuil : après 2 s de bruit à −12 dBFS, moins de 1 dB de perte entre 10–20 s et 60–70 s.

## Plafond (CONF-23)

Sans perte dans la boucle, rien ne borne le niveau : +35 dBFS après une minute de bruit à pleine échelle.

1. **Écrêtage doux dans chaque ligne**, à l'écriture : intact jusqu'à 0,5, courbe en tangente hyperbolique vers 1. En infini seulement. Coupé en Freeze, sinon le niveau tenu descendrait.
2. **Garde-fou sur l'effet**, après Width et avant Output : intact sous +3 dBFS, jamais au-delà de +6 dBFS. En infini et en Freeze. C'est lui qui garantit le plafond : aucun écrêtage par ligne raisonnable ne le tient à tous les réglages.
3. **Passe-haut du premier ordre à 5 Hz** sur l'injection, en infini seulement : une composante continue de −60 dBFS montait à −10 dBFS en sortie.
4. **Entrée et sortie de ces modes** en 50 ms. Hors de ces modes, les échantillons ne sont pas touchés.

Écartées : l'écrêtage seul avec un plafond bas, plus coloré et sans garantie ; un limiteur de boucle, qui abaisse les anciennes couches à chaque nouvelle et contredit la règle 7.

Seuils : +6 dBFS au plus sur bruit à pleine échelle, 10 min aux réglages par défaut, puis 30 s à Width 200 seul et combiné à Spread 0 et Density 0, Size 10, Low cut 1 kHz, Depth 50 ou Shape −100, avec et sans Freeze ; hors infini et Freeze, effet linéaire au bit près et distorsion sous 0,1 % à −12 dBFS ; entrée continue de 0,01 : sous −40 dBFS, et moins de 1 dB d'écart entre 10–20 s et 50–60 s.

## Limites connues

- Au-dessus du genou, les couches fortes perdent 4 à 6 dB en 5 min ; les couches faibles restent.
- En quittant l'infini ou Freeze, le garde-fou s'efface en 50 ms : une traîne encore pleine peut dépasser +6 dBFS en s'éteignant.
- L'hôte n'est pas prévenu quand la traîne annoncée change ; certains peuvent la mémoriser (essai manuel).
- Une composante continue déjà dans la boucle y reste quand Decay passe à l'infini : le passe-haut n'agit que sur l'injection.
- Un tempo qui bouge érode une traîne calée sur lui : les fondus de 50 ms s'enchaînent ([ADR 0015](0015-calage-au-tempo.md)).
