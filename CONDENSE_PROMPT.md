# CONDENSE — Compresseur de dynamique

Conçois Condense, un compresseur mono et stéréo de la famille Confine et Contort. Rédige la conception en français et les libellés de l’interface en anglais. La première mission porte sur la conception sonore et la maquette interactive. Attends leur validation avant de coder le plugin.

## Le geste musical

Sur une boucle de batterie, je veux descendre le seuil jusqu’à ce que le son prenne du corps, laisser passer le claquant de la caisse claire et régler le retour du gain à l’oreille, juste avant le coup suivant. Si je pousse trop loin, je veux pouvoir garder cette texture en parallèle et retrouver l’attaque du son direct avec un seul potentiomètre. En un clic, je dois pouvoir comparer le résultat au signal d’origine à niveau perçu proche.

Prends FabFilter Pro-C 3 comme référence de polyvalence et de lisibilité. Une couverture des usages courants de Pro-C 2 serait déjà un excellent résultat. Invente ta propre interface et tes propres lois de compression. Privilégie la rapidité de réglage sur une voix, une basse, une batterie ou un bus de mixage. Limite la première version à un compresseur large bande, quatre styles et une détection simple.

## Quatre styles, une seule façade

Affiche les quatre choix en permanence. Un clic change le comportement en conservant les réglages de l’utilisateur. Le changement de style doit rester distinct du chargement d’un preset.

| Style | Intention sonore | Épreuve d’écoute |
| --- | --- | --- |
| **VCA** | Précis, peu coloré, attaque et retour faciles à caler sur le rythme. Style par défaut. | Lier un bus de batterie avec 2 à 3 dB de réduction en gardant l’impact. |
| **FET** | Dans l’esprit du 1176, attaque très rapide, retour nerveux, grain plus marqué quand on le pousse. | Écraser des micros d’ambiance puis en réinjecter 25 % sous le direct. |
| **Optical** | Dans l’esprit du LA-2A, prise progressive et retour en deux temps qui garde la mémoire des passages soutenus. | Stabiliser une voix en préservant les consonnes. Observer la récupération après une syllabe puis après une longue note. |
| **Vari-Mu** | Entrée en compression très douce, ratio qui augmente avec le niveau, légère coloration harmonique. | Donner de la cohésion à un mix avec 1 à 2 dB de réduction sans effacer le relief. |

Pour chaque style, précise la détection, la courbe de transfert, la réponse temporelle et la coloration éventuelle. Distingue les styles à réduction comparable, même sans saturation. Pas de modélisation exhaustive des circuits.

Garde Threshold, Ratio, Attack et Release au même endroit. Affiche les temps en unités réelles et indique les valeurs nominales quand la réponse dépend du signal. Pour Vari-Mu, définis ce que représente le ratio affiché. Explique comment les commandes modulent le caractère propre à chaque style. Évite les réglages inertes et les changements de valeur silencieux.

## Régler et comparer

- **Threshold, Ratio, Attack, Release** forment le premier plan. Place **Knee** et **Range** au second plan. Range plafonne la réduction en dB, utile pour éviter qu’un coup de grosse caisse ne creuse trop le mix.
- **Mix** reste visible de 0 % direct à 100 % traité. Aligne les deux voies dans le temps. Utilise un mélange linéaire en amplitude pour que deux signaux identiques restent au même niveau à 50 %.
- **Auto Gain** estime la perte de niveau sur la voie compressée et la compense avant Mix. Affiche le gain ajouté. Prévois une correction lente et bornée, stable pendant les silences, qui préserve les variations musicales et le ducking. Laisse **Makeup** disponible comme ajustement manuel de la voie traitée et **Output** comme gain final après mélange.
- **Bypass** figure en toutes lettres en haut à droite, accessible même quand le panneau de détection est ouvert. Il restitue l’entrée à gain unitaire, y compris si Output a changé, avec transition sans clic et latence constante. Signale l’état par le texte et le contraste. Quitte l’écoute du détecteur dès l’activation du bypass.
- Lie les canaux stéréo par défaut pour préserver le centre. Propose des plages, unités, valeurs initiales et lois de réglage pour chaque paramètre.

## Side-chain

Un bouton **Side Chain** ouvre un volet compact. Même fermé, il indique la source et les filtres actifs. Propose **Internal / External**, un passe-haut et un passe-bas indépendants à pente fixe, chacun désactivable, et **Listen** pour écouter le signal filtré pendant l’appui. Les filtres agissent uniquement sur le détecteur. Aucun égaliseur multibande.

En mode externe, indique clairement l’absence de bus connecté et ne bascule jamais implicitement sur l’entrée principale. Distingue cette situation d’un bus connecté mais silencieux lorsque l’hôte le permet. Vérifie deux gestes simples, réduire l’influence du grave sur un bus et faire respirer une basse au rythme d’un kick externe.

## Une signature visuelle propre à Condense

Avant de dessiner, ouvre les références des dépôts voisins, depuis leur dossier parent.

- Confine — `confine/docs/ui/default.png` et `confine/docs/ui/mockup.html`
- Contort — `contort/docs/ui/studio.html` et `contort/docs/ui/matrix.html`

Reprends la fenêtre d’environ 1 000 px de large, la barre de 48 px avec nom à gauche et presets centrés, le graphite, IBM Plex Sans, les chiffres tabulaires, le dessin des potentiomètres et les graduations fines. Garde le bleu pour le signal et l’orange pour la réduction. Adapte les proportions au compresseur. Évite les façades vintage et les changements de thème entre styles.

**Le signe distinctif de Condense est la lecture du retour du gain entre deux événements.** Consacre le centre à quelques secondes d’historique. Aligne sur le même axe temporel l’enveloppe bleue du détecteur et une trace orange de réduction qui descend depuis 0 dB sur sa propre échelle. Rends la ligne de seuil déplaçable et synchronisée avec Threshold. En externe, identifie explicitement le signal qui pilote la compression.

Ajoute une courbe de transfert compacte pour lire Ratio et Knee, et des indicateurs In, GR et Out avec valeurs en dB. GR mesure la réduction avant compensation et mélange. À 25 % de Mix, on doit toujours voir la compression forte de la voie traitée. En bypass, indique clairement que la réduction appliquée est nulle.

## Première livraison

1. Rédige dans `docs/SPEC.md` une spécification concise avec schéma du trajet audio et du détecteur, paramètres, comportement des styles et protocole d’écoute à niveau compensé. Identifie les hypothèses à valider à l’oreille.
2. Livre dans `docs/ui/mockup.html` une maquette autonome hors ligne. Simule des enveloppes reproductibles et calcule les courbes et mesures à partir des réglages. Mentionne discrètement la simulation. Les commandes doivent agir sur les mêmes données, y compris le seuil manipulé dans le graphe. Permets de figer l’historique pour comparer les styles sur le même passage.
3. Prépare cinq scènes rappelables avec des réglages crédibles, **Drum Glue**, **Parallel Room**, **Vocal Level**, **Mix Bus** et **Kick Duck**. Ouvre sur Drum Glue avec une réduction déjà lisible. Dans Kick Duck, permets de simuler la déconnexion du bus externe.
4. Teste les interactions dans un navigateur. Vérifie notamment le retour du gain entre deux coups, la conservation des réglages entre styles, Mix à 0, 25 et 100 %, Auto Gain pendant un silence, Listen puis Bypass et la lisibilité du volet ouvert. Fournis des captures de la vue principale, du side-chain externe et du bypass. Distingue les vérifications visuelles des essais audio à venir.

Arrête-toi après cette livraison et indique les choix sonores ou ergonomiques qui restent à arbitrer.
