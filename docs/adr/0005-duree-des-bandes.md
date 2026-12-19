# ADR 0005 : Low decay et High decay

Statut : accepté le 20 décembre 2026, avec le plan de CONF-12. Précise la règle 4 de SPEC.md et assouplit le backlog.

## Filtres

- Deux filtres en plateau par ligne, dans la boucle, à 250 Hz et 4 kHz, du **second ordre** (pente RBJ 1, forme à variables d'état). La sortie est prise avant eux : le premier écho n'est pas filtré.
- Le gain d'une bande est celui d'un Decay raccourci au pourcentage réglé. Ce sont toujours des coupures, donc la boucle reste stable. Coupure bornée à 100 dB par passage.
- À 100 %, le filtre laisse le signal intact au bit près. Les changements sont lissés sur 20 ms, et suivent le fondu de 50 ms quand Size ou Spread change.
- Les filtres du premier ordre du prototype ont été écartés : d'après le calcul, +30 % à 50 % et jusqu'à +387 % à 10 %.

## Méthode de mesure

- Impulsion sur les deux entrées. Silence avant le premier écho retiré, puis filtre passe-bande (4 biquads, Q = 3) à 100 Hz ou 10 kHz, **appliqué à rebours dans le temps**, puis franchissement de −60 dB comme dans l'ADR 0004.
- Le rendu couvre tout Decay, et pas seulement la durée de la bande : couper le médium plus long créerait une marche que le filtre à rebours transforme en énergie dans la bande.
- La mesure est vérifiée à 3 % près sur un signal synthétique, à 0,5, 2 et 8 s.

## Domaine

Écart sous 15 % quand toutes ces conditions sont réunies :

1. réglage de 25 à 100 % ;
2. Decay × réglage ≥ 8 × Size ;
3. Spread ≥ 1 % à 10 kHz, **Spread ≥ 25 % à 100 Hz**. Plus bas, les lignes presque égales battent entre elles dans la bande étroite, et sa durée n'est pas définie, filtres neutres compris. Une bande de mesure plus large fait pire.

## Mesures hors critère (sans seuil)

48 kHz, Decay de 2 et 8 s, Size 10, 60 et 320 ms.

| Cas | 100 Hz | 10 kHz |
| --- | --- | --- |
| Spread 1 à 10 %, réglage 25 à 100 % | −28 % à +24 % | −7 % à +3 % |
| Spread 25 à 100 %, réglage 10 à 20 % | −5 % à +14 % | 0 % à +4 % |

## Conséquences

- La durée toutes bandes, celle que rapporte `confine-render`, raccourcit aux réglages par défaut (8 s devient 6,7 s). « Decay » désigne la durée du médium.
- Les tests de CONF-10 et CONF-11 qui attendent des échos d'un seul échantillon fixent Low et High decay à 100 %. Leurs seuils sont inchangés.
- La charge des 32 filtres n'est pas mesurée (CONF-25).
