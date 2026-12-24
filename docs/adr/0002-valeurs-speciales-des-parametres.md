# ADR 0002 : encodage des valeurs spéciales et table des paramètres

Statut : accepté le 19 décembre 2026, avant CONF-05. Complète SPEC.md sans la contredire.

## Contexte

SPEC.md donne des plages comme « 0,2 à 60 s, puis ∞ » ou « Off, 20 à 1000 Hz » sans dire comment la valeur spéciale est stockée. Or les identifiants et les plages sont figés dès la première version, et les sessions enregistrées en dépendent. Par ailleurs, `confine-render` (CONF-03) et le moteur n'ont pas le droit de dépendre de JUCE.

## Décision

1. **Table unique dans `engine/ParamTable.h`**, sans JUCE : identifiant, plage, courbe, défaut, texte de valeur et lecture du texte. `plugin/` en tire ses paramètres JUCE, `confine-render` lit la même table, et un test compare la table à une copie des valeurs de SPEC.md.
2. **Valeurs spéciales dans la plage continue**, seuils repris de la maquette :
   - `decay` : flottant de 0,2 à 60 s, courbe logarithmique. À partir de 59,5 s la valeur est ∞, affichée « ∞ ». La butée haute vaut ∞.
   - `low_cut` : 20 à 1000 Hz, logarithmique. Sous 21 Hz, c'est Off (défaut = 20 Hz = Off).
   - `high_cut` : 1 à 20 kHz, logarithmique. Au-dessus de 19,5 kHz, c'est Off (défaut = 20 kHz = Off).
   - `pre_delay` : 0 à 2000 ms, courbe cubique (`n³`) pour plus de finesse aux temps courts, comme la maquette. `size` et `mod_rate` sont logarithmiques, comme le dit SPEC.md.
3. **Synchronisation :** `pre_delay_sync` et `size_sync` sont des énumérations de 15 entrées : Off, puis 1/64, 1/32, 1/16, 1/8, 1/4, 1/2, 1/1, chacune suivie de sa version pointée. Si la valeur est Off, `pre_delay` ou `size` s'applique ; sinon la note prime et la valeur en ms est ignorée. L'interface (J3) fait le lien avec le bouton Sync.
4. **Interrupteurs :** `freeze` et `bypass` sont des booléens, texte « No » et « Yes ». `bypass` est le paramètre de contournement de l'hôte.
5. **État de session :** document XML de racine `Confine`, attribut `stateVersion` (1 aujourd'hui), un élément `PARAM id= value=` par paramètre, avec la valeur réelle et non normalisée, pour survivre à un changement de courbe. Racine inconnue, version absente, malformée ou supérieure à celle connue, ou XML illisible : tous les paramètres reviennent à leur défaut. Valeur hors plage : bornée. Valeur illisible ou identifiant inconnu : ignoré. L’interface ajoute des éléments à côté des `PARAM`, sans changer `stateVersion` ([ADR 0016](0016-interface.md)).

## Conséquences

- Toute modification d'un seuil spécial change le comportement des sessions existantes : elle exige un nouvel ADR.
- Les valeurs en ms de `pre_delay` et `size` restent stockées même quand la synchronisation est active.
