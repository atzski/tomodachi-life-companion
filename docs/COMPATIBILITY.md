# Compatibilité

## Jeu
| Version | Build ID de `main` | Origine | Déclarée |
|---|---|---|---|
| 1.0.0 | `56BF85BD53541346…` | Dépôts communautaires | Oui |
| 1.0.1 à 1.0.3 | Inconnu | — | Non |
| 1.0.4 | `B39FEF373FB12154385D012AAB3BC99E…` | Journal d'Eden sur le Thor, 2026-12-14 | Oui, **module chargé** |

[1.0.4](https://mynintendonews.com/2026/07/23/tomodachi-life-living-the-dream-updated-to-version-1-0-4-patch-notes/) est la dernière version connue ; sa mise à jour est présente sur la carte SD du Thor.
Le build ID réel apparaît dans le journal d'Eden, ligne `build_id=…, name=main`.
Build non déclaré : Eden refuse le module et la page affiche « MODULE NON CHARGE » avec la raison.

Pour en ajouter un : table `Builds` de `src/module.cpp`, seule source (le script la recopie dans le paquet).

## Plateforme
| Élément | Valeur relevée |
|---|---|
| Appareil | AYN Thor, Android 13, QCS8550 |
| Eden Duo | 1.4.1 (runtime 25) |
| Processeur émulé | NCE : pas d'appel de fonctions du jeu |
| Surface secondaire | 1240 × 1080 |
| Runtime minimal du paquet | 18 |
| Architectures | arm64-v8a |
