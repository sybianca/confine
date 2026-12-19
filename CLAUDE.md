# Confine

Réverbération d'ambiance extrême en VST3, AU et CLAP. Projet personnel, non commercial, tenu avec un sérieux professionnel. Cible : macOS. Windows et Linux : compilation et tests en CI, sans garantie d'usage.

## Sources de vérité, dans cet ordre
1. docs/SPEC.md : comportement, paramètres, seuils mesurables
2. docs/ui/ : dimensions, couleurs, textes et états de l'interface
3. docs/BACKLOG.md : ordre de travail et critères d'acceptation
Si deux sources se contredisent, ou si une spec est infaisable, arrête-toi et dis-le. Ne tranche pas en silence.

## Architecture
engine/     moteur audio C++20, aucune dépendance à JUCE
plugin/     AudioProcessor, paramètres, état, presets
ui/         composants JUCE, textes dans ui/Strings.h
tools/      confine-render : rendu hors ligne WAV vers WAV
tests/      tests du moteur et du plug-in (Catch2)
libs/       JUCE et clap-juce-extensions, sous-modules figés
docs/adr/   une page par décision qui s'écarte des specs

## Thread audio : interdits absolus
- allocation, libération, verrou, entrée-sortie, journalisation, exception
- toute opération dont la durée dépend d'un autre thread
Toute la mémoire est réservée dans prepare(). L'interface lit et écrit par atomiques ou par file sans verrou.

## Règles de code
- Les identifiants de paramètres de SPEC.md sont définitifs.
- Tout réglage continu est lissé. Aucun clic lors d'une automation.
- Protection contre les dénormaux à l'entrée de processBlock.
- Aucune constante audio sans nom ni unité : kFadeMs, pas 50.
- Aucune dépendance nouvelle sans accord.
- Zéro avertissement du compilateur dans engine/, plugin/ et ui/.

## Originalité
Blackhole et Supermassive sont des références d'écoute. Ne reprends ni nom, ni apparence, ni texte, ni preset. N'analyse pas leurs binaires.

## Dépôt public, licence AGPLv3
- En-tête SPDX-License-Identifier: AGPL-3.0-only dans chaque fichier source.
- Toute dépendance, police comprise, est inscrite dans THIRD_PARTY.md avec sa version et sa licence. Vérifie sa compatibilité avant de la proposer.
- Aucun secret, chemin personnel, certificat ni fichier audio sans droits dans un commit.
- Code, commentaires, commits et README en anglais.

## Hôtes de test
Ableton Live (VST3, AU) et Reaper (VST3, AU, CLAP). Live ne charge pas CLAP. Tu ne peux pas déclarer un essai en hôte réussi : donne la marche à suivre et attends le retour.

## Ce que tu ne peux pas juger
Tu n'entends pas le son. N'écris jamais qu'un rendu « sonne bien ». Fournis des mesures et des fichiers WAV dans build/renders/, puis demande une écoute.

## Terminé veut dire
1. chaque critère d'acceptation est couvert par un test, ou listé comme vérification manuelle
2. les tests passent, et tu montres la sortie réelle de la commande
3. auval, pluginval et clap-validator passent si plugin/ ou ui/ a changé
4. la story est cochée dans docs/BACKLOG.md
5. un commit par story, préfixé par son identifiant
Un test qui échoue se corrige dans le code. Ne relâche jamais un seuil sans accord.
