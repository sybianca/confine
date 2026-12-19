# ADR 0001 : versions des dépendances

Statut : confirmé le 19 décembre 2026 par CONF-01 : les trois commits s'assemblent et produisent VST3, AU et CLAP en binaire universel. Les validateurs (CONF-02) restent à passer.

## Décision

| Dépendance | Référence | Commit |
| --- | --- | --- |
| JUCE | 9.0.7 | `ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a` |
| clap-juce-extensions | branche `main` | `cacbc07d54a86f35c2c4430ab37cdb57b6b746da` |
| Catch2 | v3.16.1 | `08092139210881f01a34e60c5f2fd6afa0ea4024` |

## Raisons

- Les sources de JUCE 9.0.7 ne contiennent aucun code CLAP. L'extension reste nécessaire.
- L'historique de l'extension mentionne des compilations de test avec les dernières versions de JUCE 7, 8 et 9 depuis le 4 décembre 2026. Son README ne cite encore que JUCE 6 à 8.
- JUCE 9.0.7 embarque le SDK VST 3.8.0, sous licence MIT.

## Conséquences

- L'assemblage exact de ces trois commits a été compilé le 19 décembre 2026 (macOS 26.6, Xcode 27.3, arm64 et x86_64), sans avertissement dans nos cibles. L'extension CLAP embarque clap 1.2.10 (`195b42a0`) et clap-helpers (`a380c978`).
- Une mise à jour se fait dans un commit séparé, après passage de tous les validateurs.
