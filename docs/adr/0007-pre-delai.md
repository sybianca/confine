# ADR 0007 : pré-délai

Statut : accepté le 22 décembre 2026, avec le plan de CONF-14. Précise SPEC.md.

## Décision

1. **Retard stéréo sur la seule entrée de l'effet**, avant la diffusion. Le son direct n'y passe pas et la latence annoncée reste nulle.
2. **Changement en cours de lecture : fondu de 50 ms** entre deux têtes de lecture, comme pour Size et Spread. Un changement arrivé pendant un fondu attend sa fin. Écartée : la tête qui glisse, qui fait varier la hauteur comme un écho à bande.
3. **Premier son de l'effet** : premier échantillon au-dessus de −120 dBFS. Il arrive à Pre-delay plus la ligne la plus courte, à un échantillon près. La diffusion garde un trajet direct, elle ne le décale pas.
4. **Traîne annoncée à l'hôte** : Pre-delay plus la durée du réseau, avec le minimum et la montée décrits dans l’[ADR 0011](0011-montee.md).
5. **Pre-delay sync** reste sans effet jusqu'à CONF-24.

## Conséquences

- Pre-delay vaut 40 ms par défaut : les tests qui comptent les échos depuis l'impulsion fixent `pre_delay` à 0.
- Mémoire : 2000 ms stéréo, environ 3 Mo à 192 kHz, réservés dans `prepare()`.
