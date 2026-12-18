# Rétro-ingénierie

Niveaux de preuve : **Vérifié** (testé ici) · **Source** (code ou documentation tiers) · **Piste** (non vérifié).

## Conteneur de sauvegarde — Vérifié
Fichiers `Player.sav`, `Mii.sav`, `Map.sav` à la racine, et dossier `Ugc/`. Petit-boutiste.

| Position | Contenu |
|---|---|
| 0x00 | `u32` magique `0x01020304` |
| 0x04 | `u32` version du format (1 observé) |
| 0x08 | `u32` début du tas |
| 0x20 → tas | paires `(u32 clé, u32 valeur ou position)` |

- Clé 0 = changement de type pour les paires suivantes. Sinon, clé = MurmurHash3 x86_32 (graine 0) du nom du champ.
- Types pairs : valeur simple. Type suivant, impair : tableau du même type, `u32 nombre` puis les éléments, dans le tas.
- Textes UTF-16 de taille fixe : 0x1A = 16, 0x1C = 32, 0x1E = 64 caractères.
- Valeurs d'énumération et noms de sols : même fonction de hachage sur leur nom.

Essai sur une vraie sauvegarde : 3810 + 910 + 302 champs, 5 habitants, 173 objets.

**Codes de type — Vérifié (2026-12-15).** Chacune des 26 catégories de `GameDataList` tombe sur un seul code dans les trois
`.sav`, sans conflit (deux lecteurs écrits séparément) : 0 Bool, 1 BoolArray, 2 Int, 3 IntArray, 4 Float, 5 FloatArray, 6 Enum,
7 EnumArray, 8–11 Vector2/3 (+Array), 17 String64Array, 18 Binary, 19 BinaryArray, 20 UInt, 21 UIntArray, 22 Int64, 23 Int64Array,
24 UInt64, 25 UInt64Array, 28–31 WString32/64 (+Array), 32 Struct (entrée racine, hachage = Murmur3 du nom du fichier).
Dispositions des codes lus par le projet : [DATA_MODELS](DATA_MODELS.md). Non lus faute de besoin : 4 scalaire, 8–11, 17.
Piste : un champ Player de type 18 (`0xeb28f2c4`) manque dans la `GameDataList` de base ; la sauvegarde viendrait d'une version à jour.

## GameDataList — Vérifié
`GameData/GameDataList.Product.100.byml.zs` : BYML **gros-boutiste** (magique `BY`, version 7). Racine `{Data, MetaData}`, `Data` =
26 listes par type. Chaque entrée n'a que `Hash`, `DefaultValue`, `ArraySize`/`TotalSize`, `SaveFileIndex` : **aucun nom de champ**,
seuls les enums gardent leurs `RawValues` (ex. états d'objet `Lock, New, Arrived, Opened, Obtained`, défaut `Lock`).
`MetaData.SaveTypeHash` = Murmur3(`Mii`, `Player`, `Map`). Les noms se devinent puis se confirment par Murmur3.
Lecteur du projet : `src/byml.*`, versions 2 à 7, les deux boutismes, écrit d'après la description publique (zeldamods.org).

## Terrain — Vérifié
`MapGrid.GridX.GridZ.FloorKeyHash` : 9 600 cases, 120 × 80, **colonne par colonne** (`x * 80 + y`).
Les huit sols présents ont tous un nom retrouvé par hachage : Water, Grass, Beach, Seaside, Concrete, Asphalt_Road, Clover, Soil.
L'image obtenue montre une île cohérente, objets alignés au terrain. Orientation confirmée dans le jeu par l'utilisateur.
Les 9 600 `FloorKeyHash` de la vraie sauvegarde sont tous des lignes de `FloorModel` (`TestRealCatalog`).

**Emprises.** Vérifié : ligne `MapEditSetting` de l'acteur, ou à défaut de son parent, colonnes `ActorOnGridRegionSetting`
(9 colonnes, dont `All`, `OnlyCenter`, `OnlySouth`) ; 370/508 acteurs, 171/173 objets posés (seul `ObjStepStone` n'en a pas).
Probable : lecture en 9 bits `(dy+1)*3+(dx+1)`, nord = dy −1, déduite des noms des colonnes.
Non prouvé : comment `RotY` tourne l'emprise. 180° est sans ambiguïté ; pour 90° et 270°, le sens est inconnu et le toucher
de la carte prend les deux (`TurnedFootprint`, `src/places.cpp`). Sur la vraie sauvegarde, les 59 objets posés connus du
catalogue (hors mauvaises herbes) sont retrouvés par un toucher sur leur propre case (`TestPlaces`).

## Correspondances sauvegarde ↔ tables du jeu (2026-12-15, RomFS de base)
Vérifié (`TestRealCatalog`, `CheckRealMore`, et sondes indépendantes hors dépôt) :
- Nourriture : clé = `FoodParam.TemporaryId` (0 à 464). Témoin : boutique du jour 4/4 possédés avec `TemporaryId`, 0/4 avec `TextureId`.
- Vêtements et tenues : emplacement = clé × 16 + couleur (couleurs 0 à 7 observées). Vêtement → `Cloth.ClothIndex` ; tenue →
  `Coordinate.SaveIndex`. **Piège :** le nom de ligne `CoordinateNNNN` diffère de `SaveIndex` sur 24 lignes ; nom et icône suivent la ligne.
- `CoordinateClothInfo.__RowId` (entier) = `Coordinate.ComponentsHash.CoordinateClothInfoRef` (347/347) ; colonnes `<Type>Hash` = `Cloth.KeyHash`.
- Objets d'extérieur : `KeyHash`/`ActorKey` = Murmur3(`Actor.Key`, nom court), 2 693/2 693 sans collision. `Actor.ParentActorHash` =
  Murmur3(nom sans `_NN`) pour 1 397 des 1 452 acteurs à suffixe ; les 55 autres valent 0 (`DecoRock_*`, `HouseUgc*`).
  Une variante de couleur prend nom, prix et emprise de son parent (noms : 445 par le parent contre 150 en exact).
- Styles de pièce : `RoomStyleVariationGroupData.Variation[].RoomStyleHash` = Murmur3(nom de ligne), 272/272 ; nom et prix par le
  groupe. Seul `Simple00` n'a ni groupe ni nom. (Corrige les « 19 styles sans nom » de la recherche précédente.)
- Trésors et styles : un champ de sauvegarde par objet (`Player.GoodsInfo2.<nom>`, 263/263 ; `InteriorRoomStyleInfo.<nom>`, 273/273).
- Historique : 13 des 27 `DataStringId` = Murmur3 d'une ligne de `MiiHistoryParam` ; `MsgLabelPrefix` ne vaut le nom de ligne que 3 fois sur 78.

Probable ou inconnu :
- `ColorIndex` d'une tenue complète = index dans `CoordinateClothInfo.Color` (1 à 8 variantes) : probable.
- Les 14 autres `DataStringId` : identifiants entiers de `TroubleParam` / `InvitingDemo` ? Non indexés.
- Unités des prix (`FoodParam.Price`, `Price.Price`, `GoodsParam.*Price`) : non vérifiées. Quatre vêtements ont 17 icônes : inexpliqué.
- Langue sans archive `Mals/` (USpt, EUru, EUpt possibles) : le companion prend EUen. Ce que fait le jeu est inconnu.

## Données en direct — Piste prioritaire
Le système GameData est de la même famille que celui de *Tears of the Kingdom*, pour lequel `totk_gamedata.h` lit tables et index en mémoire.
Hypothèse : trouver un seul pointeur global donnerait tous les champs de la sauvegarde, en direct, avec les mêmes clés.

Méthode prévue, en lecture seule :
1. `main` du jeu de l'utilisateur dans Ghidra ; build ID noté.
2. Chercher la fonction MurmurHash3, puis ses appels avec des noms de champs connus.
3. Remonter au gestionnaire et comparer sa structure à celle de TotK.
4. Valider : même argent, mêmes noms que la sauvegarde, puis une variation vue en jeu.

## Positions des Mii en direct — Incertain
Absentes de la sauvegarde, comme « chez lui » ou « dehors » (recherche du 2026-12-16 : [DATA_MODELS](DATA_MODELS.md)). Il faut trouver la liste des acteurs et leur matrice. Après GameData.

## Portraits des Mii
| Voie | État | Commentaire |
|---|---|---|
| A. Relecture d'une texture que le jeu dessine | Probable | Runtime 24, Vulkan, 2 demandes/s. Exact, mais seulement ce que le jeu a affiché : conserver en cache |
| B. Reconstruction depuis les données du visage | Incertain | Géométrie lisible (modèles BFRES `Model/Mii*`, os `set_*`, caméra `GfxSnapshotSetting/MiiIcon`), textures dans `Tex/Pack/MiiParts.bntx` ; mais formules de placement des pièces du visage dans l'exécutable, et teintes de peau 100 à 113 introuvables dans la RomFS |
| D. Découpe dans l'image finale du jeu (« Liste des habitants ») | **Vérifié sur le Thor (0.4.0)** | Voie retenue (D9) |
| C. Images fournies par l'utilisateur (`user:`) | Possible | Secours, pas automatique |

Essai décisif pour A : repérer une cible de rendu stable contenant un visage (une note publique évoque 256×256, non vérifiée).
Tant qu'aucun portrait exact n'existe, afficher le nom, pas un faux visage.

## Interface du jeu — Source
Mises en page BFLYT et animations BFLAN dans des archives `.blarc`, en zstd **sans dictionnaire** : 544 archives lues, 0 échec
([ASSETS](ASSETS.md)). L'ancienne mention d'un dictionnaire (`Pack/ZsDic.pack`) ne vaut pas pour `Layout/`.

## Reconnaître l'écran du jeu
Code : `src/screen_context.*`, une seule table en tête du `.cpp`. Image de 1920 × 1080 que l'hôte copie (RGBA8 **sRGB**).

**Piège des captures.** Une capture faite par `adb screencap` porte le profil Display P3 de la dalle : `#FFC100` y est écrit
(245,195,67). La comparer telle quelle à la table fait tout rater. Convertir d'abord : linéariser, P3 → sRGB (D65), réencoder.
Preuves : profil ICC des 89 captures du 2026-12-15 ; après conversion, papiers et bandeaux tombent à 3 près sur les couleurs des fichiers ;
la copie de l'hôte donne `#FFC100` exact (sonde 0.2).

| Écran | Signe | Origine |
|---|---|---|
| Boutique | bandeau des catégories (`Menu_ShopTop_00`, y 4–14), papier (marge droite, x 1900–1914, y 240–600) **et** porte-monnaie | captures : nourriture, vêtements, intérieurs, extérieur ; fichiers : créations, rachat |
| Entrée d'une boutique | `Menu_ShopFade_00`, mêmes tons que le bandeau | captures : nourriture, extérieur ; fichiers : les autres |
| Construction | touche de la caméra (`L_ButtonCameraChange`, 1752–1866 × 36–90), ou bouton orange de fin | captures |
| Construction, éléments | `Menu_Item_00` / `N_Build_00` : pied crème et touches L et R à x 485 et 1431, y 712 ; « Tout afficher » : les mêmes 628 px plus haut, sur papier crème | captures |
| Face à un habitant | les deux ronds crème du bas à droite (Y en 1598, 971 ; X en 1799, 964) **et** leurs dessins marine ; mêmes pixels dans toutes les pièces, dehors et pendant une réplique | captures (2026-12-16) |
| Encyclopédie, première page | volutes `#F5E2A5` des quatre coins | captures (2026-12-16) |
| Île, menu X, habitants, transition | inchangés | captures |
| Outils de sol, atelier, autres tiroirs | — | fichiers seulement |

- `Menu_ShopTop_00` est une **pièce** (`prt1`) de chaque boutique ; ses couleurs sont dans la surcharge de la pièce, pas dans sa
  mise en page. Elle couvre le haut du papier (y 0 à 240 au plus).
- `_VariationType` déplace la barre de nom : centre y = 75 (vert, rose) ou 100 (crème, jaune). Seuls 103 des 128 px sont peints.
- `_VariationKey` rétrécit la bande de touches : 505, 354 puis 196 de large. Seule la touche de la caméra reste toujours.
- Les touches L et R encadrent 8 catégories en construction ; 4, 7 ou 10 pour la nourriture, les objets et les vêtements.
- Les captures sont de nuit. De jour, non vu pour la construction ; la bande reste sous 171 même sur du blanc (calcul).

- La vue caméra de la construction cache sa touche après quelques secondes : écran inconnu, la page Bâtir reste.
- Les statistiques de « Infos sur l'île » sont lues comme la transition jaune ; les autres pages de ce menu, la fontaine et le journal sont inconnus. Sans effet.

### Reconnaître les news (0.9.0)
`Screen::News`, deux signes, dans la table de `src/screen_context.cpp` :

1. **Le studio** : seize points du pupitre et du sol, hors du présentateur, du bandeau et du titre, dans chacune des trois images de `Event_News_00` (`NewsBGBack_00` de côté, `01` de face, `02` de près, large de 2120 et vue à `tx` 100 ou -50). Dix points sur seize, à 10 près.
2. **Le reportage** : le bord gauche du bandeau de l'insigne (`N_ContentTelop_00`) : le blanc autour de la boule, puis l'ombre bleue dessous. Son bord droit suit la longueur du titre et n'est pas lu ; le logo non plus, parce qu'il tourne.

Vus sur captures : le studio de face (16 points), le studio de près (12), un reportage. D'après les fichiers seulement : le studio de côté et la vue à -50. Ailleurs, 3 points au plus. Aucune fausse reconnaissance sur 114 captures du 15 décembre et 149 du 16.

Ordre de lecture : encyclopédie, ronds de face à un habitant, news, construction.

Non reconnus : le générique (`Event_NewsFade_00`) et les transitions. La page s'ouvre donc au premier plan du studio. Ensuite un seul contexte tient du studio aux reportages ; un écran inconnu ne le ferme qu'après 30 s (`NewsHold`), l'île en 0,6 s et deux images.

**Carte de profil (0.9.0, vue sur captures le 2026-12-16).** `MiiTouch_MiiProfile_00` : nom centré en (296, 101), zone de 400 × 50, échelle 0,8. Le nom est redessiné avec
la police du jeu et comparé. Le jeu pose lettre après lettre, chacune avec son contour blanc de 4,5 px qui entame la précédente, et chacune jusqu'à un
demi-pixel de sa place calculée (décalage vertical propre à chaque lettre, sans règle trouvée). Cinq noms réels : écart 0,12 à 0,17. Une lettre ou un accent
de différence : 0,31 au moins, sur ces noms et 80 noms inventés, sauf lettres dessinées pareil (I et l). Limite 0,22. 114 captures sans carte : aucun nom.
Nom net : tout autour des lettres, à 3 px, le contour est blanc (écart de 3 sur 255 au plus sur quatre cartes) ; la main du jeu a le même marine sans ce contour.
Posée à toutes les places sur quatre noms réels, aucune n'a laissé un nom « net ».

**Vu sur les écrans du jeu** (prix = colonne `Price` ÷ 100, vérifié sur nourriture, pantalon, clôture, arbres, boutiques et styles) :
- Pastille du nombre possédé sur les cases de la nourriture et de l'extérieur, absente à zéro (à l'extérieur : un seul bord de pastille vu) ; aucune vue sur vêtements ni styles.
  Dans le tiroir de construction, zéro est écrit et la case est pâle.
- Coloris en pastilles sous la case pour vêtements et styles ; une case par coloris pour les clôtures et les bacs à fleurs.
- Une tenue a un prix. Un prix au-dessus du porte-monnaie est orange.

## L'éditeur de Mii — fichiers et film (2026-12-17)
Mises en page `MiiEditor_EditorSpace_00`, `MiiEditor_ColorAll_00`, `MiiEditor_Personality_00`, `Button_ME*`, et un film du jeu (720p). Pixels en 1920 × 1080. Code : `src/mii_sight.*`.

| Élément | Place | Preuve |
|---|---|---|
| Dix parties : visage, cheveux, sourcils, yeux, nez, bouche, oreilles, lunettes, détails, maquillage | x 58, y 132 + 94·i | Fichiers et film |
| Dix réglages : bas / haut, serrer / écarter, tourner, plus petit / plus grand, aplatir / étirer | x 1701 et 1833, y 430, 531, 631, 731, 831 | Places et pâle : film ; surbrillance : prédite |
| Couleurs de peau, 2 × 7 | x 1713 et 1821, y 399 + 102·i | Fichiers et film |
| Grande palette, 10 × 10 | x 1058 + 86·c, y 187 + 88·r | Fichiers seuls ; l'ordre des couleurs est lu à l'écran |
| « Défaire » (X) | (610, 53) | Pâle : film ; allumé : prédit |
| Personnalité, 5 rangées de 8, dans le profil | x 1086 + 74·i, y 220 + 120·r | Fichiers seuls |

- **Changer de partie** : surbrillance puis appui, 18 fois sur 18. La surbrillance seule n'ouvre rien. Une rangée par appui ; image stable à la suivante, surbrillance 2 ou 3 images après.
- De la première colonne de la liste à la colonne des parties, la main arrive sur la partie ouverte (6 fois) ; dans l'autre sens, sur la première colonne de la liste (6 fois).
- Bas depuis la dernière partie revient à la première : vu une seule fois. Haut depuis la première : pas vu.
- La main ne paraît qu'après une première touche. Sa pointe est à (+14, +28) du centre d'une partie ; elle cache le haut de la tuile du dessous.
- Stick droit pivoter, clic vue de face, L et R sous-onglets, Plus « Fini », Minus « Quitter » : écrits par le jeu.
- L'ordre des réglages de la personnalité dans la sauvegarde (`Gaiety`, `Activeness`, `Audaciousness`, `Sociability`) est celui des rangées : fait repris de ltd-save-editor ([REFERENCES](REFERENCES.md)).

## L'écran de dessin — prédit, puis filmé en partie (2026-12-17)
**Film du 17 décembre** (maquillage d'un Mii, 720p) : barre, outils et couleurs sont aux places prédites. Pâle réel `#FCCC99` ; la couleur en service est un anneau plus petit, 4 px plus bas. Surbrillance ambre vue sur 4 outils, 5 changements d'outil par surbrillance puis appui (pointeur libre).
X mène la main sur l'outil en service (2 fois), X encore ouvre ses options (2 fois) : la barre reste alors allumée, les couleurs sont cachées. Pas vus : la croix le long de la barre, Y puis les couleurs, annuler et rétablir allumés.

Le reste vient des fichiers (`Layout/UGCEditor_*`, `Button_UE*`, `EditorTutorialDlg`). « Dessiné » : le jeu dessine la touche à côté du contrôle, ou la dit dans son tutoriel.
« Confirmé » : en plus, des programmes indépendants qui dessinent à la manette s'en servent ([REFERENCES](REFERENCES.md)).

| Touche | Effet | Preuve |
|---|---|---|
| L, R | Annuler, rétablir (les deux modes) | Dessiné |
| X, puis croix et A | Barre d'outils ; A choisit et rend la main à la toile | Confirmé en mode artiste ; X dessiné en mode simple |
| X sur un outil | Ses réglages (taille, forme ; « Tout effacer » pour la gomme) | Confirmé |
| Y, puis croix et A | Couleurs ; A choisit | Confirmé en mode artiste |
| Y sur une couleur | Modifier cette couleur | Confirmé |
| Stick droit ; stick gauche enfoncé | Zoom ; plein écran | Dessiné ; pas de touche pour eux dans `pad_driver` |
| Plus, Minus | Finir, arrêter | Dessiné ; jamais enfoncés |
| ZL, ZR | Raccourci choisi dans les réglages : gomme, pipette, déplacer, et un quatrième non identifié | L'existence seule ; lequel, maintenu ou non : inconnu |
| Grille, fond, mode simple ou artiste | Dans les réglages (engrenage) | Aucune touche directe |

- **Le maquillage d'un Mii ouvre le même éditeur** : `UGCEditor_DrawSpace_00` contient la feuille du visage (`P_FacePaintSheet_00`, 768 × 768, sur la toile), `UGCEditor_DlgColor_02` ses propres animations
  (`InDlg_FacePaint`), `UGCEditor_DlgPreview_00` « Couvrir » ou « Éviter » les yeux et la bouche. Barre, outils et colonne des couleurs : aucune place à part. Outils absents ou mode de départ : inconnus.
  Chemin, d'après les mots et les touches des fichiers : face à un habitant, Y « Menu du Mii », « Modifier le Mii », « Visage », l'icône du maquillage dans la colonne de gauche, « Ajouter du maquillage ».
- Ordre de la barre : annuler, rétablir, déplacer, sélection, texte, tampon, forme, remplir, stylo, gomme, pipette, effets, réglages. Mode simple : tampon, remplir, stylo, gomme.
- Lu sur l'image : barre `#FFB800` (y de 0 à 170), tuile blanche, ambre sous la surbrillance, `#FF8000` en service, pâle si refusée. Une tuile en service cache la surbrillance.
- `brush::SightOf` ne reconnaît à tort aucune des 114 captures réelles du jeu. Places, teintes et tolérances : en tête de `src/draw_sight.cpp`.

## Outils nécessaires
Ghidra (gratuit) pour l'analyse ; `tomo` pour la RomFS ; `scrcpy` pour filmer l'écran secondaire ;
le débogueur GDB d'Eden sur PC pour valider une hypothèse.
