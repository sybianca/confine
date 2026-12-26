# ADR 0021 — Heat à deux bandes

Décision acceptée après la session à l’aveugle 312fdd7a. Elle remplace le point 2 de la section Heat de l’[ADR 0020](0020-caractere-repris.md). Transformer a obtenu 5/5 sur les quatre extraits. Seuls trois extraits avaient des notes pour les six variantes.

Chaque ligne sépare le grave avec un passe-bas à un pôle de coefficient `1 − exp(−2π × 280 / Fs)`. Le complément est la différence entre le signal et le grave. Les deux bandes passent dans `tanh(d x) / d`, avec d = 140 pour le grave et 8 pour le complément. Le passe-haut normalisé à 5 Hz traite leur somme. Les réglages de mélange, de régénération et de plafond restent ceux de l’ADR 0020. Aucun nouveau paramètre ni délai de compensation.

Le traitement conserve la courbe du prototype sans suréchantillonnage. À 48 kHz, sur une sinusoïde à 9 kHz de crête 0,1 injectée dans l’étage saturé seul, la composante repliée à 21 kHz passe de −15,5 à −27,3 dBc. À 0,5 de crête elle reste à −12,1 dBc. Ce contrôle ponctuel ne couvre pas tous les produits de distorsion.

Les sessions existantes conservent leurs valeurs. Le timbre change dès que Heat agit. Sur les rendus de contrôle, Deep cellar (piano) gagne 0,1 LU, Worn tape (guitare) reste au même niveau et Low furnace (nappe) perd 2,5 LU. Ces mesures dépendent de la source et de la durée, particulièrement en Decay infini. Les niveaux des presets sont conservés.

La recette musicale de Transformer a été validée dans Ableton Live et REAPER.
