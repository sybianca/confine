# Prompts de travail

Les règles permanentes sont dans `CLAUDE.md`, que Claude Code lit seul.

## 1. Lancement, une seule fois

```markdown
Lis CLAUDE.md, docs/SPEC.md, docs/BACKLOG.md et docs/ui/ en entier avant d'écrire du code.

Ensuite, sans rien modifier :
1. Liste les contradictions, les manques et les points que tu juges risqués. Cinq au plus, classés par gravité, chacun avec ta proposition.
2. Vérifie à la source la dernière version stable de JUCE 9 et le commit de clap-juce-extensions compatible. Donne les deux références exactes que tu comptes figer.
3. Vérifie les outils présents sur cette machine et dis ce qui manque.
4. Propose un plan pour le jalon J0 seulement.

Attends mon accord. Réalise alors J0, story par story, et arrête-toi à la fin du jalon avec :
- le résultat réel de auval, pluginval et clap-validator
- la marche à suivre pour charger le plug-in dans Ableton Live (VST3, AU) et Reaper (VST3, AU, CLAP)
- ce que tu n'as pas pu vérifier
```

## 2. Une story

```markdown
Réalise CONF-XX.

1. Reformule en deux phrases ce que l'utilisateur ou le moteur saura faire de plus.
2. Écris d'abord les tests tirés des critères d'acceptation, et montre qu'ils échouent.
3. Implémente le strict nécessaire. Ne commence pas la story suivante.
4. Lance la suite complète et montre la sortie.
5. Si le son change, rends les fichiers de référence avec confine-render et donne le tableau avant / après : durée mesurée, crête, niveau RMS.
6. Termine par : fait, non vérifié, à écouter.
```

## 3. Revue de fin de jalon, dans une session neuve

```markdown
Tu relis le jalon JX de Confine. Tu n'as pas écrit ce code. Ne modifie rien.

Cherche, dans cet ordre :
1. violations des règles du thread audio : suis tous les appels depuis processBlock
2. écarts entre le code et docs/SPEC.md : plages, défauts, identifiants, seuils
3. tests qui passeraient même si la fonction était cassée
4. cas limites : bloc de 1 échantillon, taille de bloc variable, 192 kHz, tempo absent, mono, état corrompu

Pour chaque défaut : fichier et ligne, scénario concret qui échoue, gravité. Ne signale pas les questions de style. Si tu ne trouves rien de grave, dis-le.
```
