# ADR 0017 : effets de caractère

Statut : accepté le 24 décembre 2026, après écoute de maquettes. S’écarte du périmètre initial de SPEC.md (19 paramètres).

## Contexte

À l’écoute, Confine est jugé satisfaisant mais prudent. Quatre pistes ont été retenues : chorus dans la boucle, filtre balayé en sortie, saturation qui s’emballe, shimmer.

## Décision

Des réglages dosables, à 0 par défaut, ajoutés après les 19 premiers avec un `versionHint` supérieur. À 0, le rendu est identique au bit près. Livrés un par story (CONF-45 à 48), puis placés dans la fenêtre (CONF-49).

### Swirl (CONF-45)

La boucle reçoit un mélange de la prise fixe et de la prise en mouvement, celle qu’on entend : `boucle = fixe + Swirl × (mouvante − fixe)`, avec le gain de la ligne. Le mélange n’ajoute jamais de niveau, donc la boucle reste stable. Rate et Depth le pilotent ; à Depth 0, Swirl ne fait rien.

L’[ADR 0010](0010-modulation.md) avait écarté la modulation dans la boucle : la hauteur dérive et la durée change. C’est ici l’effet recherché, à la demande.

## Conséquences

- Au-dessus de 0, l’écart de hauteur dépasse Depth, les aigus s’usent plus vite (interpolation à chaque passage) et la traîne peut être plus courte que Decay, Decay infini compris.
- Freeze coupe Swirl avec la modulation, en 50 ms.
- La courbe de réponse l’ignore, comme Depth.
