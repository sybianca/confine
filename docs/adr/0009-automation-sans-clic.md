# ADR 0009 : automation sans clic

Statut : accepté le 22 décembre 2026, avec le plan de CONF-16. Précise le backlog et modifie le point 3 de l'ADR 0006.

## Mesure

- Sinus de 220,25 Hz à 0,25 d'amplitude, Mix 50 %, Size 120 ms, Decay 0,6 s, de 44,1 à 192 kHz. Pas 220 Hz : un pré-délai de 2000 ms y tient un nombre entier de périodes et ne s'entendrait pas.
- Chaque paramètre : un aller et retour de 1 s par sens, puis des sauts francs entre ses deux butées, huit par seconde.
- **Pic au-dessus de 5 kHz** (passe-haut d'ordre 8) sous **−70 dBFS**. Mesuré à 48 kHz avant ce seuil : −79 dB au plus pour un changement propre, −40 à −47 dB pour le clic ci-dessous.
- Le critère de saut maximal reste : au plus 1,5 fois celui des deux réglages tenus, plus 0,002. Seul, il voit mal un changement lent non lissé.
- Les paramètres encore sans effet (Pre-delay sync, Shape, Size sync, Freeze, Rate, Depth) doivent rendre un son identique au bit près. La story qui en branche un doit le retirer de cette liste, et il est alors mesuré.
- Size et Spread : à Density 0, le rendu pendant le fondu de 50 ms est exactement le mélange de l'ancienne et de la nouvelle tête de lecture. La hauteur ne glisse donc pas.

## Défaut corrigé

Les passe-tout de diffusion s'arrêtaient à Density 0 et vidaient leur mémoire (ADR 0006, point 3). En repartant d'un coup, ils faisaient entendre un clic. Ils **tournent désormais en permanence** ; à 0, la sortie de l'étage reste l'entrée, bit à bit, et à coefficient nul ils ne sont que des retards. Écartée : redémarrer à vide avec une entrée en fondu, plus complexe.

## Conséquences

- La diffusion coûte le même calcul à Density 0 qu'ailleurs (charge non mesurée, CONF-25).
- Un balayage continu de Size ou Spread enchaîne des fondus : ni clic ni glissement, mais un effet de phase ou de crans reste possible. Seule l'écoute le juge.
