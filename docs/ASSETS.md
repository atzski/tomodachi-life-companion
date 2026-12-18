# Ressources

**Aucune ressource du jeu n'est stockée ici ni distribuée.** Le module les lit à l'exécution dans le jeu du joueur.

## Sources d'Eden Duo
| Préfixe | Contenu | Usage |
|---|---|---|
| `icon:` | Icône du jeu | Utilisée par le PoC |
| `romfs:` | Fichiers du jeu, mise à jour comprise | Phase 2 |
| `base:`, `aoc:` | Jeu sans mise à jour, contenus additionnels | Au besoin |
| `sysfont:` | Police système (runtime 23), à convertir par le module | Secours |
| `user:` | Fichiers déposés par le joueur (runtime 17) | Secours |
| `module:` | Image produite par le module | Carte, boutons, portraits |
| `file:` | Fichier du paquet | Créations originales uniquement |

## Emplacements vérifiés (RomFS de base, 2026-12-14)
66 343 fichiers, 6,4 Go. La mise à jour 1.0.4 n'est pas dans cet export : le module lira la version fusionnée par Eden.

| Ressource | Chemin | Vérifié |
|---|---|---|
| Mises en page | `Layout/*.Nin_NX_NVN.blarc.zs` (zstd sans dictionnaire, SARC) | 544 archives lues, 0 échec ; BFLYT v9, 2187 BFLAN |
| Textures d'interface | `timg/__Combined.bntx` de chaque archive | Surtout BC4, aussi BC7, ASTC 4×4, BC5 ; tous décodés (ASTC par le décodeur de l'hôte) |
| Polices | `Font/Font.Nin_NX_NVN.bfarc.zs` (+ `_CNzh`, `_KRko`, `_TWzh`) | Lues : OpenType sous masque XOR (clé = 4 premiers octets ^ `7F9A0218`) |
| Textes | `Mals/<langue>.Product.100.sarc.zs` | 263 MSBT, 25 662 textes en EUfr |
| Icônes d'objets | `Icon/*.bntx.zs` | Présentes |
| Liste des champs | `GameData/GameDataList.Product.100.byml.zs` | Présent |
| Tables d'objets | `RSDB/*.Product.100.rstbl.byml.zs` | Présentes |

Mises en page de référence : `MiiTouch_MiiProfile_00`, `MiiTouch_RelationRanking_00`, `Common_GaugeSatisfy_00`,
`Common_DialogBase_00`, `Button_Main_00`, `Menu_ResidentList_00`, `Island_Main_00`, `Island_RelationGraph_01`.
Textes utiles : `ReplaceMsg/RelationMeterRank` (ressentis), `ReplaceMsg/Character` (personnalités).

## Relations (2026-12-15, RomFS de base)
- `Island_RelationGraphMulti_00` : `RelationMulti_L^t` 32 × 64 BC5, dernière colonne : rouge 255 sur les lignes 27–38 (98 et 118 aux
  bords), vert (forme) 5, 21, 45, 78, 135, 222 sur 21–26, 255 sur 27–38, 227, 126, 80, 49, 19, 6 sur 39–44. Noir du matériau (0, 0, 0) :
  bords noirs, cœur à la couleur du lien. Mots `T_*` 200 × 64 à 0,55 ; portraits 256 × 0,8.
- `Island_RelationGraph_01` : `RelationArrow_00^t` (une pointe, vers la droite) et `RelationArrow_01^t` (deux), 488 × 148 BC5 : rouge =
  contour blanc (noir du matériau = couleur du lien), vert = forme. `P_Arrow_00` posé en 390 × 128. Noms `T_MiiName` blancs, contour (0, 4, 13).
- `RelationMulti_Arrow00^t` (32 × 64, pointe vers la droite) : bout des liens d'amour `W_Line*Love`. `OneWayLoveBase_L/C/R^s` (128 × 288, corps
  lignes 50 à 236) et `_C2^s` (80 × 288, les deux ronds) : nuage `W_LoveBase_00`. Rose (255, 96, 143), mutuel (255, 71, 95) ; encre (25, 1, 6).
- Le companion lit `RelationMulti_L^t`, `RelationArrow_00^t` et ces cinq images ; sans elles, traits unis et flèches remplacées par une barre.

## Liste des habitants, mesurée sur l'image du jeu (2026-12-15)
Image 1920 × 1080, 1.0.4, captures du Thor. Fond `#FFC100`, rond `#FFD05A`, encre `#002240`.
- Six colonnes, centre x = 230 + 292 × i ; première rangée y = 301. Portrait 237 × 237, échelle 0,95 de `Button_ResidentList_00`.
- À 85 px à gauche du centre, le rond fait 164 ou 167 px de haut et finit 83 px sous le centre ; 182 ou 183 px pour la case choisie.
- Nom (`T_Text_00`) : 0,6 × 0,95 de la police, 260 × 0,95 px au plus, mélangé en lumière linéaire. Écart au texte redessiné (pire carré
  de 5 px) : 0,10 à 0,16 ; avec un accent ou une lettre de plus, de moins ou changée : 0,24 et plus. Seuil 0,20.
- Deux copies de la même liste ne diffèrent d'aucun pixel ; un portrait est dit changé au-delà de 10 pixels.
- **Pages, d'après `Menu_ResidentList_00.bflyt` :** la liste ne défile pas. Pages de 12 (2 rangées de 6, `L_MiiMovePos_00..11`), rangée 2
  à y = 661,5 (`L_Tum_06` T(−730, −130) × 0,95), indicateur `L_PageIndicator_00` à y = 876, page suivante par glissement
  (`N_SlideList_00`, piloté par le code) ou ZL/ZR. Flèches `Button_PageTurn_00` (BC4 65 × 128, oscillation de 14 px sur 120 images) dans
  les boîtes x 49–168 et 1749–1868, y 466–591.
- La vague du fond (`Common_MenuBG_00` `P_Wave_00`, `#FFD978`, motif `#FED05A`) passe sous la liste et monte jusqu'à y = 812–884 selon
  la copie : les sondes acceptent tous ces jaunes. Encre des noms lue sur le canal rouge (fond rouge 254–255 ; écart au vert ≤ 6/255).
  Sondes latérales en (60, 700) et (1860, 700), hors des flèches (`#FFC100` sur 3 copies).
- **Non vérifié sur une capture :** plus de six habitants (rangée 2, flèches, pages), chapeaux et très grandes coiffures, autres langues.

## Icônes `Icon/` (2026-12-15, RomFS de base)
- 11 425 fichiers, tous en block-linear, sélecteurs identité : ASTC 5×5 sRGB (`0x2F06`) 10 298, ASTC 4×4 sRGB (`0x2D06`) 729,
  ASTC 6×6 sRGB (`0x3106`) 298, BC1 sRGB (`0x1A06`) 100. La plus grande : 3107 × 1748 (`MiiNews_Wrestling*`). Une texture par fichier.
- Alpha mesuré : `Floor_Grass`, `Food000`, `Coordinate0018_00` détourés (coin transparent, centre opaque) ; `Travel_Alhambra` (BC1)
  et `MiiNews_Wrestling` entièrement opaques (`TestRealTextures`).
- Noms (`Catalog::IconPath`, sans ouvrir le dossier) : `Food%03d` (`TextureId`), `GoodsParam.IconName`, `<ligne Cloth>_NN`,
  `<CoordinateNNNN>_NN` (nom de ligne, pas `SaveIndex`), nom exact de l'acteur, `Floor_<sol>`, `Room_Style_<style>`.
  Absents mesurés : 8 objets de `BuildingInfo2` sur 385, 3 sols sur 39 (`RoomInvalid`, `Seaside`, `UGC`).
  `FacilityFountainPark_Large` n'est pas une icône (scène 1920 × 1080) ; `HouseOneRoom_<type>` : seulement probable comme règle générale.
- Décodage (`BntxImage`, `src/game_files.*`) : couche 0 ; BC1 (formules d'Eden), BC3, BC4, BC5, BC7, ASTC de 4×4 à 12×12. Refusés
  (`nullopt`) : R8G8B8A8, BC6, SNORM, pitch-linear. Sur la console, l'ASTC passe par `EdenDsmodHostExtensions::decode_astc` de l'hôte,
  gardé par `ConfigureBase` si `struct_size` le couvre et lu par `HostAstc()` ; sans lui, une icône ASTC est indisponible. L'hôte refuse
  plus de 2048 px de côté : l'image est découpée en tuiles alignées sur les blocs (aucune couture sur 3107 × 1748). Il attend le pool
  commun d'Eden : jamais depuis `sample`/`tick`. Sur PC, les tests utilisent `third_party/eden-astc` ([REFERENCES](REFERENCES.md)).
- `Downscale` : boîtes en lumière linéaire, pondérées par l'alpha (une couleur unie reste exacte ; noir + blanc sRGB → 188).

## Carte de l'île (2026-12-15, RomFS de base)
- Sols : `Icon/Floor_<nom>.bntx.zs`, 300 × 300 ASTC sRGB ; couleur = médiane, canal par canal, de x 120–179 sur 30 lignes, 30 lignes
  sous le haut de la face (première ligne où la colonne 150 est opaque). Mêmes valeurs que `research/carte.md` §3.3.
- Objets : `Icon/<acteur>.bntx.zs`. Maison : `HouseOneRoom_<type>` (labels de `ReplaceMsg/Character`) ; les 5 façades d'une vraie île
  ont la couleur du type de leur habitant sur une capture du jeu. Sans icône : `HouseOneRoom` seul, `FacilityFountainPark`, `Seaside`.
  `FacilityFountainPark` : scène `Icon/FacilityFountainPark_Large.bntx.zs` (1920 × 1080), découpée par nous.
- `RSDB/FloorModel` (39 rangs) : `Priority`, `IsLowland`, `AlbedoTextureName` (vide pour `Water`, `Seaside`, `UGC`, `RoomInvalid`),
  `Edge{Line,Corner,LShape}MaskTextureName` (même préfixe `Edge00`…`Edge03`).
- Textures : `Tex/GroundTexture_<sol>_Alb.bntx.zs`, ASTC 6 × 6 sRGB 1024², niveau 0 seulement, gardées en 160 px. Masques
  `Tex/Edge0N_{Line,Corner,LShape}_Msk.bntx.zs`, BC4 256² (Corner : coin haut-gauche ; Line : moitié gauche ; LShape : tout sauf
  le coin bas-droit), gardés en 128 px. Rien n'est copié dans le dépôt : lu à l'exécution.
- Couleurs mesurées sur la capture de l'écran du haut `thor05/top1.png` (une seule capture, heure et éclairage du moment) :
  rebord de mur `#CED3DF` (1820, 570) ; face `#B1BDCF` (1820, 578–588) ; écume `#D2E3E4` (1673–1688, 640) ; eau peu profonde
  `#80C1B8` (médiane de 600–700 × 760–775) ; eau moyenne `#4F8EB9` (1712–1727, 640) ; eau profonde `#3D6EA0` (médiane de
  700–900 × 980–1040).
- Coût mesuré (PC, x64 /O2, sans AddressSanitizer) : chargement 470–510 ms (6 textures, 3 jeux de masques, icônes), dessin de
  2400 × 1600 en 120–145 ms, petite carte en 10 ms. En Debug + AddressSanitizer : 8,3 s et 2,8 s. Mémoire gardée : ~0,9 Mo
  (textures et masques) ; pendant le dessin, la toile de 15,4 Mo et des tables par case.
- Bulle : `Layout/Island_HouseMiiFace_00` (`BalloonFuwa^s`, `BalloonFuwaLine^s`) ; P_Line_00 40 × 50 pied à −14, W_Balloon_01 200 × 128
  à 0,8 × 1 centre +72, P_MiiFace_00 100 × 100 centre +75, couleur de matériau (255, 246, 156, 180). Silhouette : `MiiSilhouette_00^s`
  de `MiiTouch_MiiProfile_00`.

## Modèles du jeu (2026-12-15, RomFS 1.0.0)
**Textures (BNTX).** `BntxImage` lit aussi BC3 (0x1C, fichiers `*_Trs`) et BC7 (0x20, maisons), et un niveau
réduit : `max_side` prend le plus petit niveau dont le grand côté a encore ce nombre de texels. Nombre de niveaux :
u16 à `BRTI+0x16` ; adresses : tableau à `BRTI+0x70`. La hauteur de bloc d'un niveau réduit est la plus petite qui le
contient. Vérifié : niveaux 128, 64 et 32 de textures BC1, BC3, BC4 et ASTC tirées au hasard, comparés au niveau 0 réduit.
Restent non lus : BC5 signé (normales), RGBA8 brut, BC6.

**Modèles (BFRES).** FRES 10.2, petit-boutiste, textures à part. Mesuré sur les 191 modèles des 121 fichiers que
nomment les objets extérieurs, les falaises, la plage et les bordures (RomFS 1.0.0) :

| Quoi | Où |
|---|---|
| Modèles | adresse à 0x28, nombre (u16) à 0xDC ; un FMDL fait 0x78 octets |
| Sommets et indices | un seul bloc, adresse à `*(0xB0)+8` |
| FMDL | +08 nom, +18 squelette, +28 formes (0x60 chacune), +38 matériaux (0xB0 chacun), +6A et +6C leurs nombres |
| Squelette | +04 bits 12–14 : 0 quaternion, 1 angles d'Euler (Rz·Ry·Rx) ; +10 os (0x58) ; +18 indices ; +38 os, +3A lisses, +3C rigides |
| Forme | +10 sommets, +18 niveaux de détail (0x38 chacun), +52 matériau, +54 os, +5A influences, +5B nombre de niveaux |
| Matériau | +10 shader, +20 noms de textures, +38 samplers, +40/+48/+50 états, +58 paramètres |

- Sans influence, la forme entière suit son os. À une influence, les sommets rigides sont dans l'espace de leur os et les
  lisses dans celui du modèle. De 2 à 4 (quatre formes), les sommets sont laissés au repos.
- Laissé de côté : `gpu_pick_only`, `GpuPick`, `GpuClick`, `Wave`.
- Contrôle : 437 formes et 455 081 triangles égaux au lecteur Python de l'étude, écart maximal 5e-7 unité.

**Acteur vers modèle.** `RSDB/ModelInfo.Fmdb` : dossier au-dessus de `output` = fichier, nom = modèle. 420 des 508 objets
extérieurs en ont un (variantes de couleur comprises). Les autres n'ont que des parties.

**Parties d'un acteur.** `Pack/Actor/<clé>.pack.zs`, composant `MapObjectSubActor` : liste de Murmur3 de noms de lignes
`RSDB/SubActorSet`. Type `Free` : position et angle fixes dans l'espace du parent. Tout autre type (nacelles de la grande
roue, intérieur du marché) suit une attache non lue.

**Couleur des maisons.** Les textures `*_Cgr` ont 16 lignes. `OuterHouseChangeColorSetting` (même archive) nomme ses
réglages `Hilight_NN_<personnalité>` : NN donne la ligne. Le lien entre NN et la ligne est **déduit** ; il coïncide avec
les cinq maisons vues à l'écran. Cela remplace « l'ordre du fichier, non prouvé ».

**Images posées par le jeu.** Les textures `Dummy_*` n'existent pas dans le RomFS : photos, dessins du joueur. La partie
qui les porte n'est pas dessinée.

**Falaises et bordures.** `GfxCliffSystem.CliffModel` : modèle, variante de texture, poids (30 pour les variantes 1 et 2,
absent pour la première). `GfxGroundSystem` : fichier des bordures, répétition du sol 4, rotation 7°.

**Île.**
- **Côtes.** 47 tuiles : 14 formes, tournées par quarts, plus le plein. Terre à 0, plage à -1, mer à -1,07 unité
  (déduit des modèles et d'une capture). Une case fait 2 unités.
- **Couleurs mesurées sur une capture du jeu** (sRGB) : herbe (170,191,105), béton (238,232,229), asphalte
  (110–128, 123–137, 139–153). La lumière est **réglée sur ces couleurs**, pas lue dans les fichiers du jeu. Le test
  exige les médianes d'herbe, de béton et d'asphalte à 12 près.
- **Lumière de l'heure** (`src/daylight.*`). `EnvSystem/System.gfx__EnvSystem` : 8 clés, une toutes les 3 h (soleil, ciel,
  brume, exposition, ombre, courbes de couleur) ; heures des périodes dans `ClockSystem/*.game__TimeRangeParam`.
  La lumière par défaut ci-dessus est celle de **14:16**, pas de 07:37 (écart moyen 11 au sol contre 34).
  Les cinq échelles (soleil, ciel, brume, face au sud, feuilles) ne sont pas dans les fichiers : réglées sur 18 matériaux
  de trois captures, 07:37, 14:16 et 22:19. Passage linéaire d'une clé à l'autre : supposé.
- **Soir** : `Evening` va de 17 h à 19 h ; coucher à 18,02 h (`SunsetHour`) ; clé de 18 h orangée, aucune variante de météo ni de saison dans cette table.
  Film du 17 décembre à 18 h 28, 18 matériaux, écart quadratique moyen sur 255 : lumière d'après-midi 50,9 ; table seule 23,6 (trop verte de 28, pas assez
  bleue de 11) ; avec `EveningLight` (1,28 / 0,69 / 0,66) et `EveningHaze` (0,43 / 0,50 / 3,08), **réglages à nous**, 9,4. Réglé sur une moitié des matériaux,
  le modèle donne 10 sur l'autre. Mer : sept teintes, 79,5 puis 8,4 avec `EveningSea` (0,56 / 0,42 / 0,66). Lampadaires allumés : lumières de nuit mises.
  L'encodeur du film décale nos propres couleurs de 6 au plus. Une seule capture ne dit pas si l'écart à la table vient de l'heure, des nuages ou de la saison.
- **Lumière propre des matériaux** : options du shader (`enable_emission`, `enable_night_emission`,
  `enable_emission_with_switch`, `enable_transmission`) et leurs paramètres. Les fenêtres des maisons n'en reçoivent
  jamais : elles disent qui est là.

**À nous :**
- Seuil de découpe 0,4 ; textures `_e0` à 30 % ; gris pour une maison de personnalité inconnue.
- Une unité de hauteur monte d'une unité de sol, puis l'image est resserrée de √½ : une vue à 45° (D46). Quatre échantillons par pixel (`Samples = 2`).
- Mer : distances des teintes, écume (bruit par valeurs, jamais de sinusoïde), part d'ombre sur l'eau, eau de la fontaine.
- Murs vus de face : ajout de lumière `Front`, réglé sur les murs de la côte.
- Bordure des sols assombrie de 22 %. Parc et fontaine décalés d'une case, (+1,+1).
- Poids des variantes de falaise lus comme des pourcentages. `GridUVRotate` non appliqué.
- Ballons : taille 1/55 de la carte (1/40 avant), posés sur le toit. `ResidentAt` suit la même géométrie (3,4 cases).

**Jumelles** (montrer sur la carte) : `IconIslandToolBirdView^s` de `Island_Edit_01`, BC4, encre sur la goutte de `Button_CategoryIcon_00`.

## Fiche : plats, estomac, tenue (2026-12-15, RomFS de base)
- `MiiTouch_MiiProfile_00` (jeu centré sur 1920 × 1080, y vers le haut) : T_LikeFood_00 (−887, 274) couleur (228, 37, 12) ;
  L_FavoriteFood_00/01 (−620, 216 / 152) ; dans N_Null_01 (0, −5) : T_Like_00 (−887, 86) (219, 94, 0), L_LikeFood_00..02 à y 28 / −36 / −100,
  T_Dislike_00 (−887, −175) (26, 51, 145), L_Dislike_00/01 à y −232 / −296 ; L_GaugeStomach_00 (−443, 342) à 0,9.
  `FoodListIn` (10 images) : N_Ranking_00 et W_RankingBg_00 vers 0, N_Null_01 vers 255.
- Ligne de plat `MiiTouch_FavoriteFood_00` : W_Base_01 600 × 128 à 0,75 (`BtnWdRectSS_00^s`), fond d'icône 60 × 58 (`CornerS^s`),
  P_FoodIcon_00 53 × 53 à 0,98, ombre noire 50/255 décalée (+1, −1), T_FoodName_00 405 × 47, taille 0,7 × 0,6.
- Icônes : `Icon/Food%03d.bntx.zs` (`TextureId`) ; tenue `Icon/<clé>_NN.bntx.zs` (couleur 0–99 ; tenue de départ : couleur du type, [DATA_MODELS](DATA_MODELS.md)). Mots : `MiiTouch_MiiProfile_00.msbt`,
  « ????? » = `Unknown` de `MiiTouch_FavoriteFoodList_00.msbt`.
- Estomac `MiiTouch_GaugeStomach_00` (N_Nomal_00 à 0,35) : fond `StomachBG^s` blanc 200/255, `Stomach_00^s` (255, 90, 50),
  `Stomach_01^s` (255, 128, 100), remplissage `Stomach_01` × `Stripe8_00` (255, 32, 20). L'animation `TraceRatio` (100 images) déplace
  la texture de −14 à 14. **Déduit, non prouvé :** image = `EatFullness`, une tuile = 8 px, rempli par le bas.

## Page Objets : inventaire (2026-12-15, RomFS de base)
- `Menu_Item_00` : catégories à 120 d'écart, rangées à 0,9. Icônes BC4 84 × 84 : `IconCatFood`, `IconCatTops`, `IconCatCoordinate`,
  `IconCatOther` (1re des trésors), `IconCatObj` (1re de la construction), `IconCatGround`, `IconInteriorSet`, `IconCatUGC`.
- Papier `P_Bg_00` : (255, 228, 155) imprimé en (255, 217, 127) par `MiiPresentBG_<Food|Clothes|Goods|IslandEdit|House>^r` (BC4 512),
  tourné de −10° ; choix par image de `Menu_Item_00_TypeCategory` (0 nourriture, 1 vêtements, 2 trésors, 3 construction, 4+ maison).
- `Button_CategoryIcon_00` : `DropBtn_00^s` 128 à 0,9, repos (255, 228, 155), choisi `P_BaseSelect_00` (255, 55, 0) ; icône encre.
- `Menu_ItemListTum_00` : `P_Item_00` 256 à 0,95, bas 100 sous le centre ; bulle `N_Have_00` (−114, −75), fenêtre 48 × 48 `HaveNumBase^s`
  blanche, ombre (+1, +2) noire 50/255, chiffre 0,5 en (10, 19, 51). Pas de nom sur la case : le jeu l'affiche dans une bulle.
- « Nouveau » : `Common_NewSmall_00` en (100, 98), point `New_00_00^s` 32 × 32 à 0,92 en (250, 30, 0), ombre `New_00_01^s` (+1, +1,3). Sans texte.

## Carte vivante, bulles et sons (0.9.0, RomFS de base)
- **Bulles** : `Layout/Balloon_Icon_00`, masques BC4 `MiiTouchBalloon_00..04^s` (couleur) sous `IconTrouble_00..03^s` (noir), points `MiiTouchBalloonS_00^s`. Couleurs linéaires dans le fichier.
- **Traits** : `Layout/Common_MiiAttention_00`, masques `EffectMinigame_00^t` et `_01^t`, `EffectInvitation_00^t` et `_01^t`, `EffAccident_00^t`. Réglages du Mii : `MiiEditor_Icon_Adjust_*^t` de `MiiEditor_EditorSpace_00` et `Button_MEAdjust_00`.
  Comparé à neuf vraies bulles (jaune, rose, orange) : même trait, mêmes points, même souffle ; 2 à 4 % des pixels diffèrent. L'ondulation du bord (`Indirect_Balloon`, force 0,01) n'est pas rendue.
  Le jeu les pose aussi sur le repère d'un logement (`Island_MarkingDetail_00`).
- **Mer de nuit** : l'eau seule est multipliée par 0,66 / 0,67 / 1,125 (`NightSea`, **réglage à nous**) en plus de la lumière de nuit. Ajusté sur sept teintes d'une capture de 22 h 19 : écart moyen de 17,7 à 3,1 sur 255.
- **Figures** : corps `BodyBaseDefault`, vêtements portés avec leur couleur, animations de `Model/AnimationProduct.bfres.zs`. Tête : le portrait découpé de la
  liste du jeu. Vue de dos inconnue : vers le haut, on marche de côté.
- **Attente** : `Layout/Common_LoadingIcon_00`.
- **Sons** : archives BARS 2.1, fichiers BWAV (DSP-ADPCM ou PCM16). Les noms viennent de la table SLink2 « bouton → son ». Rien n'est copié dans le paquet.

## Pages de la 0.8.0 (RomFS de base)
| Page | Fichiers |
|---|---|
| Logo | `Layout/Common_Title_00` (ballon, lettres, signe) ; « Companion » écrit avec la police du jeu. Les PNG du projet ne sont pas empaquetés |
| Onglets | quatre dessins du jeu, table `Chosen` de `src/tab_icons.h` (menu X, studio photo, encyclopédie) |
| Boutiques | `Menu_Shop*_00` : papiers, vagues, logos, étiquettes ; table `Looks` de `src/shop_art.cpp`. Textes : `Menu_ShopFood/Clothes/House/Goods_00.msbt` |
| Bâtir | `Island_Edit_01`, `Button_IEBbuild_00`, icônes des objets ; couleurs et seuils dans `build_look` (`src/build_draw.h`) |
| Atelier | `UGCEditor_DrawSpace_00`, `DlgColor_00`, `Button_UEColor_01`, patrons `UgcEditorMask` |

Blocs et façades créés : leur modèle porte un autre nom (`Ugc01_00Common`), donné par `ComponentsKey.ModelInfoRef` ; le matériau à
habiller se reconnaît à sa texture `Dummy_*`. 26 blocs et 26 façades s'ajoutent ainsi aux 420 modèles du catalogue.

## Fichiers à fournir par l'utilisateur
Dans `local/` (ignoré par Git) ou hors du projet :
1. **RomFS** : reçue. **ExeFS** encore utile, pour les données en direct.
2. **Vidéos à 60 FPS** de menus : bordures ondulées, bouton pressé, ouverture d'un dialogue, changement d'onglet.
3. **Logo du projet** en SVG ou PNG haute définition. Seule une image de conversation existe.

Le fichier NSP de `Game/` ne suffit pas. Son sommaire est lisible (5 entrées, jeu de base), mais tout le contenu est
dans des NCA chiffrées, que le projet ne déchiffre pas. L'émulateur, déjà configuré par l'utilisateur, exporte la RomFS.

## L'image d'un lieu ou d'un objet (0.11.1, `ThingPicture` dans `src/map_scene.*`)
Dans l'ordre, partout où une icône se montre (carte d'un lieu, journal, objets, construction, boutiques) :
1. l'icône du catalogue, `Icon/<clé>.bntx.zs` ;
2. la même en grand, `Icon/<clé>_Large.bntx.zs`. Preuve : pour les 11 lieux qui ont les deux, c'est la même image (3,6 / 255 d'écart au plus) ; celle de la fontaine montre les morceaux que la table de ses parties donne à `FacilityFountainPark` ;
3. le modèle du jeu avec ses parties fixes, seul, de trois quarts, dans la lumière simple de la carte (30 à 140 ms sur PC). Dessiné par le fil des images, gardé avec les icônes.

Sur 508 objets du catalogue : 391 par l'icône, 1 en grand (la fontaine), 44 par le modèle. Parmi ces derniers, seuls la maison et les cinq panneaux de travaux peuvent se toucher ; les autres sont des parties.
Sans rien : repères du système, portes et parties d'intérieur, maison de poupée, et les formes faites pour une création du joueur (leur image vient de la création posée).
