# ADR 0004 : mesure de la durée et domaine du critère

Statut : accepté le 19 décembre 2026, avec le plan de CONF-11. Précise SPEC.md et le backlog, et assouplit le critère à Spread 0.

## Méthode

- Impulsion sur les deux entrées, Mix 100 %. Low et High decay ne sont pas encore appliqués : « Decay » désigne la durée à 100 %, les bandes relèvent de CONF-12.
- Durée : franchissement direct de −60 dB par l'énergie de Schroeder des deux canaux, depuis le premier son de l'effet. C'est le calcul de `confine-render`.
- Écartées : la pente entre −5 et −35 dB, en deux points (prototype) ou par régression. Toutes deux dépassent les seuils dans des cas où le franchissement direct les tient.

## Domaine

1. **Decay ≥ 8 × Size** pour les deux seuils (5 % dès 2 s, 12 % en dessous). En dehors, les échos sont trop espacés pour définir une durée : Size 2000 ms et Decay 0,2 s donnent plus de +800 %.
2. **Spread ≥ 1 %** pour la durée. À Spread 0 les 16 lignes sont égales, et la matrice fait sortir l'énergie de ce que la sortie capte, puis l'y ramène. La boucle décroît juste, mais les échos entendus ne suivent pas l'enveloppe (écart de durée jusqu'à −50 %).
3. À Spread 0, on exige à la place : à Density 0, chaque écho au niveau attendu à 0,1 dB près ; au-delà, aucun écho à plus de 0,5 dB au-dessus de l'enveloppe.

## Mesures hors critère (Decay < 8 × Size, sans seuil)

Moteur de CONF-10, 48, 44,1, 96 et 192 kHz, Spread de 1 à 100 % : l'écart va de −97,5 % à +816,7 %. Les extrêmes viennent de Size 2000 ms.

## Conséquences

- L'option écartée, modifier les signes ou les prises de sortie pour que les échos suivent l'enveloppe à Spread 0, changerait le son et l'image stéréo et rouvrirait l'ADR 0003.
- CONF-13 ajoute la diffusion, qui allonge les durées courtes : ces tests devront encore passer.
