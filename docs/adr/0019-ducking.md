# ADR 0019 : ducking

Statut : accepté le 26 décembre 2026. S’écarte de SPEC.md, qui plaçait le ducking hors V1.

## Contexte

La V1 marche dans les deux hôtes. Le ducking, classé « Après la V1 » au backlog, est demandé avec une entrée side-chain.

## Décision

Quatre paramètres, `versionHint` 6 : `duck`, `duck_source`, `duck_threshold`, `duck_release`. À `duck` 0, le rendu est identique au bit près.

1. **Ce qui baisse** : l’effet seul, après le garde-fou et avant Mix. Le son direct n’est pas touché et la boucle continue de vivre : la traîne remonte intacte.
2. **Ce qui commande** : l’entrée de la piste (`Input`) ou un second bus stéréo ou mono (`Sidechain`). Le choix est explicite : un hôte peut activer le bus sans rien y envoyer. Sans signal sur le bus, rien ne baisse ; on ne revient pas à `Input`.
3. **Détecteur** : la plus forte des deux voies, en crête, retenue 7 à 14 ms.
4. **Loi** : la baisse commence au seuil et atteint `Duck × 24 dB` à 6 dB au-dessus.
5. **Temps** : attaque de 10 ms, fixe. `Release` est le temps de retour d’une baisse complète à zéro ; une baisse partielle revient en proportion. Il se compte après la retenue du détecteur.
6. **Veille** : le détecteur tourne même quand l’effet dort ([ADR 0018](0018-veille.md)). Le side-chain ne réveille pas l’effet.

La courbe de réponse ignore le ducking : elle montre la traîne, pas sa réaction au son.

## Dans la fenêtre (CONF-62)

Choisi sur maquettes le 26 décembre 2026 : une rangée « Ducking » de plus, la fenêtre passant de 1000 × 668 à 1000 × 752. Duck, Source, Threshold, Release ; Source est un sélecteur à deux positions, toutes deux visibles. Source, Threshold et Release sont grisés tant que Duck est à 0, mais restent réglables.

## Correction après le premier essai (26 décembre 2026)

Le ducking était jugé inutilisable. Mesures, side-chain de kick toutes les 500 ms : au seuil de −30 dB, la queue du kick tenait la baisse 200 ms, et l’effet ne revenait qu’à 250 ms avec le Release minimal de 50 ms. Threshold passe à −18 dB par défaut, Release à 10–1000 ms (150 ms par défaut), la retenue du détecteur de 10–20 ms à 7–14 ms.

Le son direct masquait l’effet : à Mix 35 %, baisser l’effet de 24 dB ne baissait la sortie que de 0,4 dB. **Duck dry** (`duck_dry`, 0 à 100 %, 0 par défaut) baisse aussi le son direct, avec le même détecteur et la même loi, indépendamment de Duck. C’est la seule exception à la règle « le son direct n’est jamais touché » : elle se demande, et Bypass l’annule. Dans la fenêtre : « Effect » et « Dry ».

Sans retour visuel, Threshold se réglait à l’aveugle : un **témoin « Reduction »** à droite de Release montre la plus forte des deux baisses. Le thread audio écrit un atomique, la fenêtre le relève et le remet à 0.

## Conséquences

- Les presets d’usine laissent `duck` à 0 : charger un preset coupe le ducking.
