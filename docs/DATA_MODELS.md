# Modèles de données

Règle : une valeur absente est `nullopt`. Zéro est un vrai zéro. Un nom vide signifie un emplacement libre.
Côté interface, chaque valeur `x` a un compagnon `has_x` pour afficher « indisponible » sans ambiguïté.

## Lu par le PoC
| Donnée | Champ | Type | Remarque |
|---|---|---|---|
| Nom de l'île | `Player.IslandName` | Texte 32 | |
| Argent | `Player.Money` | UInt | En centièmes (8800 = 88.00), validé sur le Thor le 2026-12-14 |
| Nom d'habitant | `Mii.Name.Name` | 70 × texte 32 | Vide = pas d'habitant |
| Satisfaction | `Mii.MiiMisc.SatisfyInfo.Level`, `.Meter` | 70 × Int | |
| Niveau affiché | `Level` + 1 | | Stocké à partir de 0 ; `Meter` = 0 à 100. À confirmer dans le jeu |
| Anniversaire | `Mii.MiiMisc.BirthdayInfo.Day`, `.Month` | 70 × Int | Hors bornes = indisponible |
| Humeur | `Mii.Feeling.Type` | 70 × Enum | Libellés à nous dans chaque langue, pas ceux du jeu |
| Problème | `Mii.Trouble.Info.Id` | 70 × UInt | 0 = aucun. Couleur de la bulle seulement, sujet masqué |
| Fin du problème | `Mii.Trouble.Info.EndGameTime` | UInt64 | Secondes Unix, même horloge que `Player.LastClockSnapshot`. 0 = sans fin (probable) |
| Logement | `Mii.Location.HouseMapId` → `MapObject.MapLink.LinkedMapId` | | Donne la case de la maison |
| Relations | `Relation.Info.RelationId.Id_a`, `.Id_b` | 2 415 paires | -1 = libre |
| | `DirectionalInfo.BaseRelationType`, `.BloodType` | 4 830 | Case 2i : ce que b est pour a. Case 2i+1 : l'inverse |
| | `Relation.Info.IsFight` | 2 415 bits | Dispute |
| Sol | `MapGrid.GridX.GridZ.FloorKeyHash` | 9 600 × UInt | 120 × 80 |
| Objets posés | `MapObject.ActorKey`, `.Location.GridPosX`, `.GridPosY` | 2 150 | Clé 0 = libre |
| Force d'un lien | `DirectionalInfo.Meter` | 2 par paire | Rang 0–6 : seuils 11, 41, 81, 120, 160, 190. 60 et 100 vérifiés dans le jeu |
| Personnalité | `Mii.CharacterParam.Gaiety`, `.Activeness`, `.Audaciousness`, `.Sociability` | 70 × Int, 1 à 8 | Grille 4 × 4 (règle de ltd-save-editor) ; vérifié sur un habitant (Patiente) |
| Amour secret | `DirectionalInfo.BitFlag`, bit 1 (valeur 2) | 4 830 × UInt, un mot par sens | Case 2i : a aime b. Case 2i+1 : l'inverse. Vu sur un seul sens d'une seule paire dans quatre sauvegardes, et la capture du jeu montre cette paire ; ltd-save-editor lit le même bit (fait seulement, AGPL, aucun code repris). Autres bits : sens inconnu, ignorés. Champ absent ou d'une autre taille : `nullopt`, rien n'est montré. Mots : `RelationMeterRank/OnesideLove_0` à `_6`, mêmes seuils (60 → 2, vérifié dans le jeu ; les autres déduits) |
| Accord au féminin | `Mii.Name.PronounType` = `She` | 70 × Enum | Choisit l'étiquette `_00` |
| Monnaie | `Player.Currency` | Enum | `Euro` vérifié face au jeu ; les autres formats ne sont pas connus |
| Langue | `Player.LastRegionLanguageID` | Enum | Ex. `EUfr` : archive `Mals/` à lire |

## Lu depuis la 0.5.0 (`src/island.*`, preuve : `CheckRealMore` sur une vraie sauvegarde, `TestIslandMore` en synthétique)
| Donnée | Champ | Type | Remarque |
|---|---|---|---|
| Année de naissance | `Mii.MiiMisc.BirthdayInfo.Year` | 70 × Int | 0 ou moins = indisponible. Âge calculé avec la date du jeu |
| Plats | `EatInfo.UltraBestId`, `.BestId`, `.RankedFoodId.Id` (3 par Mii), `.WorstId`, `.UltraWorstId` | Hachages bruts | 0 = case vide. Clé = `TemporaryId` de `FoodParam` |
| Plats donnés | `EatInfo.GivenFlag` | BinaryArray, 70 éléments de 128 o (0 o si case vide) | Bit n (poids faible d'abord) = `TemporaryId` n. Élément de 0 o = `nullopt` |
| Estomac | `EatInfo.EatFullness` | 70 × Int | 0 à 100 ; 0 est un vrai zéro ; hors bornes = `nullopt`. Mesuré : 30/30/0/30/80 |
| Tenue | `Mii.MiiMisc.ClothInfo.<partie>.KeyHash`, `.ColorIndex` | 9 parties | Headwear, Accessory, All, Tops, Topslong, BottomsA, BottomsB, Shoes, Coordinate. Une partie absente = tenue `nullopt` |
| Tenue de départ | `Coordinate0000`, couleur 0 | — | La sauvegarde garde 0 ; le jeu montre la couleur du type (plus bas) |
| Cibles d'un problème | `Mii.Trouble.Info.TargetMiiIndex` | 4 index | −1 = aucune. Gardées brutes, non affichées |
| Données du visage | `Mii.CharInfoEx` | BinaryArray, 152 o | Taille différente ou `createId` nul = `nullopt` |
| Date du jeu | `DailyLog.CurrentPlayYear`, `.Month`, `.Day` | UInt | Validée (mois 13 refusé) |
| Historique | `MiiHistory.Info.MiiHistoryId` (Int64Array), `.Time` (UInt64Array), `.DataStringId`, `.MiiIndexArray` (4 × 64), `.ItemType`, `.ItemRawId`, `.UgcTextIndex` | 64 entrées | Lignes à −1 ignorées, tri par id ; lignes d'amour secret gardées brutes, non affichées. Mesuré : 27 entrées, heures croissantes |
| Objets posés | `MapObject.MapObjectMisc.RotY`, `.MapLink.LinkedMapId` | FloatArray, 2 150 | Arrondi en degrés ; non fini ou au-delà de 360 = `nullopt`. Mesuré sur 173 objets : 0° 101, 90° 20, 180° 25, 270° 27 |
| Inventaire brut | `Player.FoodInfo`, `ClothInfo.OwnInfoArray`, `CoordinateInfo.OwnInfoArray`, `BuildingInfo2`, `FloorInfo` : `.OwnNum`, `.State`, `.KeyHash`, `.IsNewlyOwned`, `.LastObtainedSec` | Tableaux | Clé : `TemporaryId` (nourriture), index/16 et couleur index%16 (vêtements, tenues), `KeyHash` (objets, sols). États `Lock, New, Arrived, Opened, Obtained` |
| Trésors, styles | `Player.GoodsInfo2.<nom>.*`, `Player.InteriorRoomStyleInfo.<nom>.*` | Un champ par objet | Noms fournis par le catalogue (`ReadNamedInventory`) ; pas encore appelé |

Inventaire brut de la vraie sauvegarde (en omettant seulement `Lock` avec `OwnNum` ≤ 0 ; entrées / `Obtained` / en stock / total) :
nourriture 8/7/6/21, vêtements 627/25/5/6, tenues 165/5/1/1, objets 58/5/2/5, sols 12/12/12/12.

## Types du conteneur ajoutés en 0.5.0 (`src/save_container.h`)
| Code | Type | Disposition | Preuve |
|---|---|---|---|
| 0 | Bool | Valeur dans le slot, 0 ou 1 (autre = `nullopt`) | `GoodsInfo2.*.IsNewlyOwned` : 262 × 0, 1 × 1 (sonde hors dépôt) |
| 4 / 5 | Float / FloatArray | Tableau : `u32 nombre` puis floats 32 bits | `RotY`, 2 150 valeurs ; seul 5 est lu |
| 18 | Binary | `u32 taille` puis octets | `Childcare.Pending.CharInfoEx` : 152 (sonde hors dépôt) |
| 19 | BinaryArray | `u32 nombre`, puis `u32 taille` + octets par élément (taille 0 permise) | Prouvé par contiguïté : la fin calculée de `Mii.CharInfoEx` tombe sur le champ suivant |
| 22 / 24 | Int64 / UInt64 | Dans le tas : le slot est une position vers 8 octets petit-boutistes, sans alignement sur 8 | `MiiHistory.NextId` = 27 (position ≡ 4 mod 8), `DailyLog.CurrentSumDay` = 20801 |
| 23 / 25 | Int64Array / UInt64Array | `u32 nombre` puis valeurs de 8 octets | `MiiHistoryId` 0..26 ; `Time` croissant |

Lecteurs bornés : champ absent, d'un autre type ou débordant du fichier = `nullopt` (toutes les troncatures testées sous ASan, `TestContainerMore`).

## Bulles et fiche qui suit (0.9.0)
- L'identifiant du problème est le Murmur3 d'une ligne de la table RSDB `TroubleParam`, dont `BalloonType` donne l'un des cinq types du jeu
  (`Normal`, `Relation`, `Depress`, `Love`, `Fight`) ou `None`. Nul, `None` ou fin dépassée : pas de bulle. Identifiant inconnu : bulle blanche.
- Les noms de types sont prouvés ; le lien type → couleur est probable (jaune, rose et orange `#FF8000` vus sur des captures ; bleu et rouge foncé jamais).
- Fiche qui suit : nom lu sur la carte de profil de l'image du jeu, centré en (296, 101), place confirmée sur captures. Écart < 0,22 et
  moins de 0,7 fois le suivant. Deux noms que la méthode confond entre eux ne désignent personne.

### Couleur de la tenue de départ (0.9.1)
`ClothModelParam.IsEnableCharacterColor` n'est vrai que pour quatre vêtements, ceux de `Coordinate0000` (un test relit la table). Chacun a 17 images : 00 grise, puis une par type.
Deux ordres différents, dans `TypeColorOf` (`src/catalog.cpp`) : les icônes suivent la grille des types du jeu, les textures non. Aucune table ne donne ces ordres : ils sont
**lus sur les images**, en comparant la couleur médiane de chacune à l'en-tête de la fiche du type ; échanger deux types quelconques s'accorde moins bien (test avec le jeu).
Vu dans le jeu pour un seul type, vert. Type inconnu : l'image grise. Tout autre vêtement garde la couleur de la sauvegarde.

### Chez lui ou dehors (0.9.1)
**La sauvegarde ne le dit pas, d'après nos recherches.** Témoin : une sauvegarde écrite entre deux captures du jeu, 6 habitants, 4 chez eux, 2 dehors.
Les tableaux de `Mii.sav` de 1 à 12 valeurs par habitant (booléens, entiers, énumérations, flottants, vecteurs) ont été comparés à ce partage. Deux
seulement s'y accordent : un entier qui vaut 5 pour les deux absents et 6, 2, 3, 1 pour les autres, et un groupe de 12 énumérations ; tous deux étaient
déjà identiques la veille, quand les présents n'étaient pas les mêmes. Aucun vecteur dans `Mii.sav`. `Mii.Location` ne donne que le logement
(`HouseMapId`, `RoomIndex`). Les champs dont le nom reste inconnu empêchent d'être plus affirmatif.

**Règle : une bulle veut dire « chez lui ».** Vu dans le jeu à trois moments (15 déc. 22:20, 16 déc. 09:26 et 13:57) : 8 bulles, toutes à côté du repère
d'une maison, et aucun des 6 habitants vus dehors n'en avait. C'est une observation sur une seule île, pas une preuve pour tous les types de problème.
Confirmé par l'essai du 16 décembre, 14:42 à 14:49 : de près, l'étiquette d'une maison montre le visage de qui y est. Deux maisons à bulle l'avaient ; trois maisons sans bulle
ne l'avaient pas, et leurs habitants ont été vus dehors.

**Ce que la règle ne sait pas.** Sans bulle, un habitant peut aussi être chez lui (1 sur 3 à 13:57, 2 sur 3 à 22:20) : depuis la 0.11.1, la mémoire du jeu le dit ([MEMORY_MAP](MEMORY_MAP.md), D40).
La table `WhereBasedBalancer` du jeu donne, pour qui vit seul, `MyHome` 10 à 35 et `Outdoor` 90 à 65 selon l'heure, avec `UpdatingSpanSec` 600 : probablement un
tirage toutes les 10 minutes, gardé en mémoire. Nous ne le rejouons pas : ce serait un autre hasard que celui du jeu.

## Connu, pas encore branché
| Domaine | Champs | Remarque |
|---|---|---|
| Repas, non lus | `EatInfo.LastEatId`, `TasteType`, `LastFoodGiveTime` | `LastEatId` n'est **pas** une preuve de découverte (contre-vérification) |
| Divers, non lus | `FirstObtainedSec`, `AddGameTime`, `BondInfo`, `HabitOwnInfo`, `ClothOwnInfo`, `UgcIndex` | Sens non prouvé |
| Historique | 14 des 27 `DataStringId` | Identifiants entiers, probablement de `TroubleParam` et `InvitingDemo`, non indexés ; les 13 autres = Murmur3 d'une ligne de `MiiHistoryParam` |

Relations : Invalid, Other, Know, Friend, ExFriend, Lover, ExLover, Couple, Divorce, Parent, Child, BrotherSisterOlder,
BrotherSisterYounger, GrandParent, GrandChild, Relative.
Humeurs : None, Normal, Good, Irritate, Deject, Careless, Angry, Depress, Worry.

## Fraîcheur et anti-spoiler
Sources (0.12.0, D43) : bulles, argent, faim et objets possédés viennent du jeu en marche quand il dit autre chose que la dernière sauvegarde (`src/live_data.*`, `Follow`), sinon d'elle. Le reste vient de la sauvegarde.
`Snapshot::player` est alors le `Player.sav` de la sauvegarde où seuls les champs des objets (`ThingFields`) sont ceux de maintenant ; `Snapshot::things` change avec lui, `generation` non. Le journal garde la sauvegarde seule.
Toujours masqués (aucun réglage, D16) : goûts non découverts, objets jamais vus, événements à venir, compteurs de collection incomplets.
Plats de la fiche (`src/profile.h`, `FoodLine`) : `Shown` seulement si `GivenFlag[TemporaryId]` est levé, sinon `Hidden`
(ni nom ni icône ne sortent de `FactsOf`) ; `Empty` pour une case à 0 ; `Unavailable` sans valeur, sans bits ou sans catalogue.
Inventaire (`src/inventory.h`, `Owned`) : seulement les cases à `OwnNum > 0`, dans l'ordre de la sauvegarde ; jamais de case `Lock`
ni de total du catalogue. `nullopt` (indisponible) sans table lisible, sans catalogue ou pour les créations ; liste vide = rien en stock.
`OwnedItem` porte aussi des copies : `shelf`, `color` (vêtements, tenues), `fresh`, `last_obtained` (`nullopt` si absent ou 0,
jamais écrit) et `caption` (`ShownCaption` : `nullopt` si le texte du jeu contient `\x01`, une balise qui remplace un mot ; furigana, prononciation et
grammaire ne laissent rien) et `actor` (objets d'extérieur : le même Murmur3 que dans `Map.sav`).
`ShownPrice` renvoie toujours `nullopt` (unité non vérifiée ; trésors jamais). Pas de numéro ni de total d'Encyclopédie.
Tris (`SortedOrder`, stables, indices dans la liste) avec les mots de `Common_Footer_00` : `Sort_Dictionary` (accents et casse
ignorés, sans nom en dernier), `Sort_StockNumDec` (plus grand d'abord), `Sort_Arrival` (`fresh` d'abord), `Sort_RecentObtained`
(`LastObtainedSec` le plus récent d'abord, inconnu en dernier). `Save` : ordre de la sauvegarde, sans mot du jeu. Le détail de
chaque critère est notre lecture des mots du jeu, pas une mesure de son tri.
Module (D2) : `StockFor` calcule les cinq ordres de chaque catégorie sur le fil des images (`Stock::sorted`, clés des tuiles) ;
`PublishItems` publie seulement l'ordre choisi (`inv.sort`). L'empreinte d'une tuile couvre aussi la description ; la clé de la
fiche est la même empreinte sous `module:tlc:card:`.

## Catalogue des objets (`src/catalog.*`, lu dans la RomFS du joueur, preuve : `TestRealCatalog`)
| Rayon | Table | Clé depuis la sauvegarde | Lignes (RomFS de base) |
|---|---|---|---|
| Nourriture | `FoodParam` | `TemporaryId` (0 à 464) | 465, noms et icônes 465 |
| Vêtements | `Cloth` | `ClothIndex` (−1 hors usage « Cloth ») | 1 087 (1 069 Cloth, 16 UGC, 1 AI, 1 Inner) |
| Tenues | `Coordinate` + `CoordinateClothInfo` | `SaveIndex` | 347 ; 1 338 pièces toutes dans `Cloth` |
| Trésors | `GoodsParam` | nom de ligne | 263 |
| Objets d'extérieur | `Actor`, catégories `MapObject_*` | `KeyHash` = Murmur3(nom court) | 508 (391 icônes, 370 emprises, 383 prix, 384 noms) |
| Sols | `FloorModel` | `FloorKeyHash` | 39 (36 noms, 36 icônes) |
| Styles de pièce | `RoomStyleParam` + `RoomStyleVariationGroup` | nom de ligne | 273 (272 noms et prix) |
| Historique | `MiiHistoryParam` | Murmur3(nom de ligne) | 78 |

Vraie sauvegarde résolue en entier : 8/8 aliments, 627/627 vêtements, 165/165 tenues, 385/385 `BuildingInfo2`, 39/39 sols,
173/173 objets posés (171 emprises), 9 600/9 600 cases de sol. Prix bruts, unités non vérifiées ; aucun prix pour tenues et sols.

## Bâtir (0.8.0)
- Emprise d'une chose : `WalkingGrid/<nom>.byml`, par les tables RSDB d'acteurs. Sans fiche : une case. Un quart de tour envoie (x, z) sur (z, -x).
  Preuve : sur la sauvegarde étudiée, 59 choses, 276 cases, aucune partagée, aucune sur l'eau (`TestReal`).
- Limites : `Parameter/MapUnlockSystem/System.game__MapUnlockSystem.bgyml`, niveau `Player.UnlockMapLevel`. Niveau inconnu : pas d'outil. Au-delà, de l'eau unie : rien ne dit jusqu'où ira le niveau suivant.
- Bac : objets obtenus, déjà vus en boutique, ou présents sur l'île. Jamais un objet verrouillé ou seulement annoncé. Pastille : stock moins ce que le plan utilise ; pas de pastille quand rien n'est en stock.
- Magasins et parc : un seul de chaque (à nous, seul cas vu). Leur carte saisit celui qui est debout.

**Fichier du plan** `plan_<16 chiffres hexadécimaux>.bin`, à côté du dossier des portraits, un par île (empreinte du nom, jamais le nom). « TLCP », version, île, sauvegarde, listes, Murmur3 du tout ; moins de 64 Ko. Écrit dès la fin de chaque geste, sur le fil de la sauvegarde, sous un nom temporaire puis renommé ; un échec est réessayé toutes les 3 s, et ce qui attend est écrit à la fermeture. Au plus 512 choses retirées, comme 512 choses posées ; 256 annulations. Abîmé, coupé ou d'une autre île : pas de plan. Le jeu et sa sauvegarde ne sont jamais écrits.

**Après une nouvelle sauvegarde.** Ce qui est construit quitte le plan, ce qui ne peut plus l'être y reste, en rouge, et les cases marquées sont effacées. L'historique d'annulation est oublié si quelque chose a changé.

## Boutiques (0.8.0)
| Donnée | Source |
|---|---|
| Plats du jour | `Player.FoodShopDailyItem.DailyFoodStringId` |
| Vêtements et tenues du jour | `Player.ClothShopDailyItem.DailyClothInfo.*`, `DailyCoordinateInfo.*` |
| Style de la semaine | `Player.RoomStyleWeeklyItem.RoomStyleVariationGroupStringId`, Murmur3 du nom de la ligne `RoomStyleVariationGroup` |
| Moment du réassort | `Player.CommonDailyItem.LastUpdateTime` |
| Heure et fuseau de la console | `Player.LastClockSnapshot` (heure à 0x40, décalage en secondes à 0x74) |
| Découvert, possédé | `State` et `OwnNum` de chaque famille |
| Prix, prix de rachat | tables RSDB du jeu, en centimes, montrés seulement si la partie est en euros et le jeu en français d'Europe |

`New` veut dire « proposé, jamais obtenu » : l'article n'entre pas dans les articles découverts, seulement dans
l'offre, avec la marque « Nouveau » du jeu. `Lock` n'est jamais montré.

### Quand une offre tient
- Le jour du jeu change à 5 h, la semaine le lundi à 5 h, dans le fuseau de la console.
- L'offre paraît seulement si la boutique est ouverte à l'écran et si le réassort lu est du même jour (ou de la
  même semaine). Fuseau inconnu, réassort inconnu ou horloge revenue en arrière : pas d'offre.
- Une sauvegarde écrite pendant que nous regardions (dernière lecture moins de 10 s avant, comptées même en veille) corrige l'écart entre l'horloge de la console et celle de l'appareil.

### Quand un nombre possédé tient
Les nombres et la marque « Nouveau » viennent de la sauvegarde. Ils restent tant que tout ce qui a été vu depuis prouve que rien
n'a changé : île, menu X, liste des habitants, rayons d'une boutique, transitions. Ils s'effacent dès un écran qui peut changer le stock, une
question par-dessus une boutique, deux lectures inconnues de suite, aucune lecture pendant 6 s, un trou de plus de 0,5 s (second écran caché)
ou un module démarré depuis plus de 30 s sans avoir été affiché. Ils reviennent avec une sauvegarde écrite au moins 6 s plus tard. Délais à nous.

## Aide au choix (0.9.0)
| Donnée | Source |
|---|---|
| Garde-robe d'un habitant | `Mii.Belongings.ClothOwnInfo` (70 x 1200), `CoordinateOwnInfo` (70 x 400) : un mot par index de vêtement, un bit par couleur |
| Pièces données à tout le monde | bits dont la couleur n'est pas `Obtained` chez le joueur : écartées |
| Chambre | `House.RoomSettings.BaseStyleId` (`Map.sav`, 9 par maison : séjour puis chambres), maison par `House.MapId` = `Mii.Location.HouseMapId`, case `Mii.Location.RoomIndex` + 1 ; 0 = pièce d'origine. Probable : un seul exemple, dans une maison d'un seul habitant ; maison partagée = inconnu |
| Couleurs d'un intérieur | `RoomStyleVariationGroupData` ; `OwnNum` d'un style n'est jamais montré |

Un tableau d'une autre taille est ignoré en entier : la donnée devient inconnue, jamais vide.

## Créations (0.8.0)
Source : tables de `Player.sav`, `Mii.sav`, `Map.sav` et tailles des fichiers `Ugc/` (observation ; notre
code, sans reprise de ltd-save-editor, qui est AGPL).

| Donnée | Champ |
|---|---|
| Emplacement pris | `UGC.<Sorte>.State` différent de `Lock` |
| Nom, date, identifiant | `UGC.<Sorte>.Name`, `.EntryTime`, `.Hash` |
| Forme | `UGC.Cloth.UgcClothType`, `UGC.Goods.UgcGoodsType`, `UGC.MapObject.UgcMapObjectType` |
| Vêtement porté | `Mii.MiiMisc.ClothInfo.*UGCIndex` |
| Peinture de visage | `Mii.MiiMisc.FaceInfo.FacePaintIndex` |
| Objet possédé | `Mii.Belongings.GoodsOwnInfoSlot.UgcGoodsIndex` (12 par habitant) |
| Sol posé | `MapGrid.GridX.GridZ.FloorKeyHash` = `UGC`, puis `.UgcIndex` |
| Objet posé | `MapObject.UgcObje.UgcId` (le `Hash` de la création) |
| Murs et sols de maison | `House.RoomSettings.Override{Floor,Wall}UgcHash` (9 par maison) |

Sortes : Cloth, Food, Goods, Exterior, MapObject, MapFloor, Interior, FacePaint.

Surfaces, en zstd, rangées par blocs. Toute autre taille est refusée :

| Fichier | Octets | Image |
|---|---|---|
| `.canvas.zs` | 262144 | 256 x 256, RGBA8, lumière linéaire |
| `.ugctex.zs` | 131072 / 98304 / 65536 / 32768 | 512 BC1 / 384 BC1 / 256 BC3 / 256 BC1 |
| `_Thumb.ugctex.zs` | 65536 / 16384 | 256 BC3 / 128 BC3 |

Aucune création d'atelier n'a été vue dans une vraie sauvegarde : la nôtre n'a qu'une peinture de visage.

## Journal de l'île (0.11.0, `src/journal.*`, D39)
Vérifié sur quatre sauvegardes de la même île, dans l'ordre du jeu.

| Champ | Ce qu'il dit | Preuve |
|---|---|---|
| `Player.FirstBootTime` | l'île | identique dans les quatre |
| `Player.PlayTime` (s), `MiiHistory.NextId` | l'ordre des sauvegardes | ne font que monter |
| `Mii.MiiMisc.EntryInfo.NewEntryGameTime` | l'habitant, et son arrivée (UTC) | fixe pour chacun ; la nouvelle valeur tombe entre les deux sauvegardes où il apparaît |
| `Relation.Info.TypeSetTime` (un par paire) | quand le lien a changé | trois lignes « amis » de `MiiHistory` ont exactement ces heures ; ne bouge pas avec les jauges |
| `Mii.Location.HouseMapId` | la maison | une valeur par maison, liée à `MapObject.MapLink` |
| `Player.BuildingInfo2.State` + objet posé | bâtiment eu ou non | bâtiments posés : `Obtained`/`Opened` ; absents : `Lock` |

Jamais vus changer dans une vraie sauvegarde : départ, couple, mariage, ruptures, dispute, maison partagée, bâtiment débloqué. Lus d'après les énumérations du jeu, testés en synthétique.
`Childcare.*`, `BloodMiiIndex`, `HomeLiveTime.*` : sens non prouvé, non lus.

## Rythmes prévus
| Donnée | Rythme |
|---|---|
| Sauvegarde | 5 s, deux lectures identiques |
| Positions en direct | 10 à 30 Hz |
| Contexte | 4 à 10 Hz |
| Argent, humeur en direct | 1 à 2 Hz |
