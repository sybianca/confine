# ADR 0003 : choix du réseau d'échos

Statut : accepté le 19 décembre 2026, avec le plan de CONF-10. Précise SPEC.md et corrige deux points du prototype.

## Décision

1. **Signes identiques à l'entrée et à la sortie** de chaque ligne. Avec ceux du prototype, des lignes égales s'annulent : silence à Spread 0 et Density 0.
2. **Sortie prise en fin de ligne**, avant le gain de retour. Le premier son de l'effet arrive après Pre-delay plus la ligne la plus courte. Le critère de CONF-14 est corrigé en conséquence.
3. **Positions `u_i` figées** dans une table, avec `u_0 = 0` et `u_15 = 1` : même réseau sur tous les systèmes, et Size/12 exactement à Spread 100 %.
4. **Mix linéaire**, appliqué dès CONF-10. Bypass ramène la même rampe à 0, donc aucun son d'effet ne passe quand les deux bougent ensemble. Output rejoint CONF-15.
5. **Lissage dès CONF-10** : fondu de 50 ms pour Size et Spread, rampes de 20 ms pour Decay, Density, Mix et Bypass. Un changement arrivé pendant un fondu attend sa fin.
6. **Decay** : gain de SPEC.md appliqué dès CONF-10. ∞ vaut 60 s jusqu'à CONF-22. L'hôte reçoit Decay comme durée de traîne.
7. **Entrée mono** : le même signal alimente les deux entrées du réseau.
8. **Entrée du réseau assainie** : une valeur non finie vaut 0, le reste est borné à ±64 (+36 dBFS). Le son direct n'est pas touché.
9. **Compilation** : les avertissements bloquants portent sur nos fichiers du plug-in, pas sur les sources de JUCE compilées dans la même cible.

## Conséquence pour CONF-13

À coefficient nul, les passe-tout du prototype restent un retard d'environ 60 ms : la diffusion devra être court-circuitée à Density 0.
