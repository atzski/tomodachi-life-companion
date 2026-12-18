# Références

Relevé du 2026-12-14. « Aucune licence » = consultation seulement, ni copie ni redistribution.

## Eden Duo
| Dépôt | Licence | Version étudiée | Usage |
|---|---|---|---|
| [igawa6/eden-duo](https://github.com/igawa6/eden-duo) | GPL-3.0 | `959aebb`, v1.4.1, runtime 25 | ABI, comportement réel |
| [igawa6/eden-duo-companions](https://github.com/igawa6/eden-duo-companions) | GPL-3.0 | `b49c6b8` | Exemples, décodeurs, documentation |

Aucun des deux ne parle de Tomodachi Life. Les documents d'Eden Duo se contredisent sur la version du runtime : **le code fait foi**.

Fichiers réutilisables (`native/modules/`, en-tête à conserver) :
`botw_layout_fx.h` (mises en page BFLYT et animations BFLAN, courbes comprises), `acnh_lyt.*`, `acnh_tex`, `acnh_romfs`,
`acnh_font`, `acnh_msbt`, `totk_gamedata.h` (gestionnaire GameData en mémoire, TotK 1.4.3 ; en partie MIT).

## Code tiers intégré
| Fichier | Licence |
|---|---|
| `third_party/stb/stb_truetype.h` 1.26 (Sean Barrett) | Domaine public ou MIT, texte en fin de fichier |
| `third_party/eden-astc/astc.cpp` (Eden, `959aebb`), tests PC seulement, jamais dans le module | GPL-3.0-or-later, parties Apache-2.0 (FasTC) : en-têtes SPDX du fichier, voir son `README.md` |

BC7 : Khronos Data Format Specification 1.3 (partitions, ancres, poids, modes) ; contrôlé contre Pillow, 2 048 blocs aléatoires par mode, aucun
écart (BC3 aussi). BFRES (animations et squelettes compris), BARS et BWAV : positions mesurées sur la RomFS, aucun code repris.

Masque des polices et disposition BNTX : faits relevés dans `acnh_font` et `acnh_tex` (GPL-3.0) ; code réécrit.

## Formats et outils Tomodachi Life
| Dépôt | Licence | Usage |
|---|---|---|
| [alexislours/ltd-save-editor](https://github.com/alexislours/ltd-save-editor) | AGPL-3.0 | Noms et sens des champs. Ne pas copier le code |
| [alexislours/tomo](https://github.com/alexislours/tomo) | GPL-3.0 | Extraire RomFS, SARC, BYML, MSBT, BNTX, BFRES, sons (pas BFLYT/BFLAN) |
| [alexislours/docs.ltdsave-app](https://github.com/alexislours/docs.ltdsave-app) | AGPL-3.0 | Documentation de la sauvegarde |
| [tlmodding/charinfo-ex](https://github.com/tlmodding/charinfo-ex) | MIT | Données de visage des Mii |
| [tlmodding/gamedatalib](https://github.com/tlmodding/gamedatalib) | MIT | Format GameData |
| [tlmodding/ltd-rsdb-yaml](https://github.com/tlmodding/ltd-rsdb-yaml) | MIT | Tables d'objets |
| [tlmodding/hexpat](https://github.com/tlmodding/hexpat) | Aucune | Descriptions de formats, dont BFLYT/BFLAN |
| [8bllgrl/TomodachiLTDStructs](https://github.com/8bllgrl/TomodachiLTDStructs) | Aucune | Pistes de fonctions ; version du jeu non précisée |
| [zinccat/mii_renderer](https://github.com/zinccat/mii_renderer) | Aucune | Pistes de rendu des Mii ; contient des ressources extraites, ne rien reprendre |
| [RussoPhone/tomodachi-island-ui-kit](https://github.com/RussoPhone/tomodachi-island-ui-kit) | Aucune | Mesures d'interface à vérifier dans le jeu |

`tlmodding/ltd-images` contient des images extraites : ne pas utiliser.

Programmes qui dessinent à la manette dans ce jeu : lus le 2026-12-17 pour leurs suites de touches, des faits seulement, aucun code repris (D38).
[Lucas7yoshi/TomodachiDrawer](https://github.com/Lucas7yoshi/TomodachiDrawer) (GPL-3.0), [zhouxiyu1997/friendmaker](https://github.com/zhouxiyu1997/friendmaker) (GPL-3.0),
[Xenthio/TomodachiDraw](https://github.com/Xenthio/TomodachiDraw) (aucune licence : lecture seule), [Surager/TomodachiDrawing](https://github.com/Surager/TomodachiDrawing) (PolyForm Noncommercial : lecture seule).

Guide d'extraction de la RomFS : [tlmodding](https://tlmodding.github.io/guides/dumping-romfs/).

## Companions étudiés
ACNH est le plus proche : écran carte, habitants, module d'environ 19 000 lignes qui lit police, textes et textures dans le jeu du joueur.
Zelda BotW/TotK pour les mises en page animées et GameData. *My Time at Sandrock* pour la relecture de texture.

## Images de la page du projet
`images/` montre des écrans de *Tomodachi Life: Living the Dream*, dont les personnages et les dessins appartiennent à Nintendo. Elles ne sont **pas** couvertes par la licence du code (D48).
