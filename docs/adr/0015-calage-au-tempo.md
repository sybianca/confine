# ADR 0015 : calage au tempo

Statut : accepté le 24 décembre 2026, avec le plan de CONF-24. Précise SPEC.md.

## Décision

1. **Notes de SPEC.md** : 1/64 à 1/1, chacune pointée, soit 14 valeurs. La maquette n'en montre que 9 ; elle sera complétée à J3.
2. **Note trop longue** : divisée par deux tant qu'elle dépasse 2 s.
3. **Note trop courte** : pour Size seulement, doublée tant qu'elle reste sous 10 ms (1/64 au-delà de 375 BPM). Pre-delay n'a pas de minimum. Écartée : borner à 10 ms, qui sort du tempo.
4. **Tolérance de 0,01 ms**, moins d'un échantillon : un hôte qui annonce 119,99999 BPM ne divise pas une note de 2 s.
5. **Sans tempo** (pas de tête de lecture, pas de BPM, BPM nul, négatif ou non fini) : 120 BPM, y compris si le tempo est perdu en cours de lecture. Écartée : garder le dernier tempo connu. Un tempo valide est borné entre 1 et 10 000 BPM.
6. **Changement de tempo** : les fondus de 50 ms existants ([ADR 0007](0007-pre-delai.md), [ADR 0009](0009-automation-sans-clic.md)) s'appliquent. Pendant une rampe, ils s'enchaînent, sans glissement de hauteur.
7. **Durée réelle** : le moteur donne la durée effective et le nombre de divisions (négatif : doublements). L'affichage est fait avec l'interface (J3), car l'interface générique ne sait pas lier le texte d'un paramètre à un autre et au tempo.

## Conséquences

- La traîne annoncée à l'hôte utilise les durées effectives de Pre-delay et de Size, au tempo du dernier bloc ; avant le premier bloc, 120 BPM.
- La tête de lecture n'est lisible que dans `processBlock`. Au tout premier bloc après le chargement, un tempo autre que 120 BPM arrive donc par un fondu de 50 ms, sur des mémoires encore vides.
- Un Freeze ne doit pas déplacer ses lignes quand le tempo change.
- `confine-render` prend `--bpm`, 120 par défaut.

## Limites connues

- Un tempo qui bouge érode une traîne calée sur lui, en infini surtout : chaque changement relance un fondu de 50 ms entre deux positions, et ces fondus s’enchaînent. Les écarts de moins de 0,1 % avec le tempo tenu sont donc ignorés par le plug-in ; une dérive lente finit par passer ce seuil. L’écho peut s’écarter d’autant de la note (2 ms sur 2 s). Une vraie rampe de tempo érode toujours.
