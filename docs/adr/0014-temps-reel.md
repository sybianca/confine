# ADR 0014 : garanties temps réel

Statut : accepté le 24 décembre 2026, avec le plan de CONF-25.

## Ni allocation ni verrou

1. **Périmètre** : `processBlock`, et `getTailLengthSeconds`, qu'un hôte CLAP peut appeler depuis le thread audio.
2. **Détecteur** (`tests/plugin/RealtimeTests.cpp`) : `operator new` et `delete` remplacés partout ; sur macOS, une petite bibliothèque d'interposition (`rt_interpose.c`) compte aussi `malloc`, `free` et les verrous, y compris ceux pris dans libc++. Une sonde vérifie qu'elle voit `std::mutex`. Seuil : zéro.
3. **Hors de notre code**, non modifié : JUCE entoure `processBlock` du verrou `getCallbackLock` (VST3, AU) et prend `listenerLock` à chaque automation ; l'extension CLAP peut allouer en recevant du MIDI.
4. **Tailles de bloc** : à réglages fixes, des blocs de 0 à 4096 échantillons donnent le même rendu, au bit près, que des blocs de 128.

Écartés : `operator new` seul (rate `malloc` et tous les verrous) ; RealtimeSanitizer, absent d'Apple clang.

## Charge

Seuil : **moyenne** sous 5 % d'un cœur performant M4, à 48 kHz et 128 échantillons, au pire cas. Le p99,9 est publié sans seuil : il dépend de la fréquence du processeur et des autres programmes.

`tools/confine-bench` (macOS, hors compilation par défaut et hors CI) mesure le moteur seul, en temps CPU du thread :

```
cmake --build build/macos-release --target confine-bench
build/macos-release/tools/confine-bench/confine-bench [--instances 10] [--block 128] [--rate 48000]
```

Mesure du 24 décembre 2026, Apple M4, **sur batterie, machine chargée (charge 5 à 9)**, en % de la durée du bloc :

| Configuration | Moyenne | p99,9 |
|---|---|---|
| Réglages par défaut | 0,9 | 3 à 4 |
| Tout activé, immobile | 1,7 | 2 à 6 |
| Tout en mouvement, avec calage au tempo (le plus lourd) | 3,1 | 5 à 12 |
| Idem, 10 instances, par instance | 3,3 | 10 |
| Decay infini, tout en mouvement | 2,8 | 4 à 11 |
| Freeze basculé chaque demi-seconde | 2,4 | 5 à 11 |
| 192 kHz, tout en mouvement | 11 à 14 | 16 à 57 |

Le seuil tient. À 192 kHz, aucun seuil n'est fixé.

## Coût de Shape aux petits blocs

Au-delà de |Shape| = 50, chaque bloc où Shape bouge recalcule 256 gains (`pow`). Shape allant de 55 à 100, contre Shape fixe à 75 :

| Bloc | 1 | 16 | 64 | 128 |
|---|---|---|---|---|
| Fixe | 3,3 % | 2,0 % | 2,0 % | 1,7 à 2,0 % |
| En mouvement | 6,5 % | 2,4 % | 2,1 % | 1,8 à 2,0 % |

Non corrigé : le critère porte sur des blocs de 128. Si un hôte découpe l'automation à l'échantillon, on pourra recalculer les gains au plus tous les N échantillons.
