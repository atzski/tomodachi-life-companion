# Design system

**État : appliqué par `src/game_art.cpp` depuis la 0.3.0**, fiche comparée à une capture (écart de 1 à 2 px).

## Méthode de validation
Chaque jeton (couleur, rayon, taille, espacement) entre dans la table « Validé » avec sa source :
fichier de mise en page, pixel d'une capture, ou mesure image par image. Sans source, il reste une piste.

**Les nombres des matériaux du jeu sont en lumière linéaire.** Il faut les convertir en sRGB pour les afficher ; la table
donne le résultat converti. Contrôle : capture de la fiche d’un habitant. Les verts y paraissent plus sombres, exactement de
l'écart produit par une vidéo codée en BT.601 et relue en BT.709 : c'est la capture, pas le jeu.

| Jeton | Valeur | Source | Date |
|---|---|---|---|
| Papier des panneaux, dégradé à motif | `#FFF3CD` → `#FFEEBB` | `Common_DialogBase_00`, `MiiTouch_MiiProfile_00` | 2026-12-14 |
| Bandeau ondulé de la fiche (couleur de base, changée selon la personnalité) | `#FFE6B7` → `#FFE0A2` | `P_BgWave_00` | 2026-12-14 |
| Bouton au repos | `#FFFFFF`, tranche `#E5E5E5` | `Button_Main_00` | 2026-12-14 |
| Bouton sélectionné | `#FFE453` → `#FFF1A9` | `Button_Main_00_Select` | 2026-12-14 |
| Bouton désactivé | `#E7E7E7` | `P_Invalid_00` | 2026-12-14 |
| Encre | `#002240` | `T_KeyText_00` | 2026-12-14 |
| Ombre portée | noir, opacité 50/255 | `P_BaseSh_01`, `W_BgSh_00` | 2026-12-14 |
| Jauge de bonheur | `#00DD86` | `Common_GaugeSatisfy_00` | 2026-12-14 |
| Amour / dispute | `#FFA5C5` / `#E54F4F` | `MiiTouch_RelationRanking_00` | 2026-12-14 |
| Onglet au repos / choisi | `#FFDA78` / `#FF8000` (linéaires (255, 179, 48) / (255, 55, 0)), forme `BtnWdRectSS_01^s` sans bord, texte 0,8 encre et contour blanc | `Button_CategoryText_00` (fin de `Select`) ; au repos, même couleur que le clair de la vague : à juger sur la console | 2026-12-15 |
| Fond des menus | `#FFC100` ; vague `#FFDA78` → `#FFD15A` | `Common_MenuBGPa_00`. Jaune et encre identiques au pixel au menu X (captures de la Thor) ; motif de la vague identique (aucun pixel à plus de 8/255) sur « Liste des habitants » | 2026-12-14 |

**Vague qui change la page** (`Menu_ShopFade_00`, `TypeShop` ; table `Looks` de `src/page_wave.h`, seule source, relue par `tools/build.py`). Devant / motif / derrière :
nourriture `#FFA800` / `#FFB122` / `#FF8C00` ; vêtements `#ABC4F7` / `#B9CDFA` / `#98B8F3` ; construction `#A7CA00` / `#ACD026` / `#85BD00` ; intérieurs `#E2DAD1` / `#EAE0D6` / `#CEC4B6` ;
trésors `#698245` / `#768E55` / `#5D7038` ; objets `#FF9494` / `#FF9F9F` / `#FF6E6E` ; photo (inutilisée) `#00E8D6` / `#00F4DD` / `#00CCC1` ; créations `#FF794B` / `#FF835C` / `#FF5F40`.
Onglets et news : `#FFC100` / `#FFB200` (`P_Fade_00` de `Common_FadeWipe_00`) / `#FFA800` (à nous). Un lieu donne sa couleur en entrant et en sortant, comme dans le jeu.

Fiche d'habitant d'origine (canevas 1920 × 1080) : panneau 569 × 944, carte de relation 530 × 150 espacée de 154,
portrait 115 × 115, jauge 356 × 28, coins de 20 à 32 px.

Texte : `NinDev-TCNumber` puis `SeuratCapie-EB` (ordre de `System_00`), corps = échelle × 48 px, ligne de base à 0,48 corps
sous le centre. Contour blanc de 3 px quand la couleur « noire » du texte est blanche. Motif : tuile de 768 px, échelle 1,5,
tournée de −10° autour du centre de l'écran (mesuré par corrélation sur la capture).

Personnalité : image 0–15 de `TypeCharacter`, dans l'ordre Fuwafuwa, Nikoniko, Honwaka, Mattari, Kirakira, Gangan, Waiwai,
Meramera, Mojimoji, Kicchiri, Sin, Jikkuri, Tekipaki, Baribari, Sabasaba, Bassari. Établi par les couleurs des boutons de
`Menu_MiiCharacteDistribution_00`.

Relations (`Island_RelationGraphMulti_00`, animation `TypeRelation`, nombres linéaires du matériau) : trait = blanc de
`W_LineAB_00`, mot = noir de `T_AB_00` (contour = couleur du trait). Les couleurs des cartes de relation de la fiche sont ces traits.

| Image | Trait | Mot | Lien (déduit des teintes) |
|---|---|---|---|
| 0 | (146, 190, 229) | (0, 35, 66) | autre |
| 1 | (22, 180, 80) | (0, 35, 66) | connaissance (vérifié) |
| 2 | (255, 212, 0) | (66, 13, 0) | ami (vérifié) |
| 3 | (255, 60, 120) | (66, 13, 0) | en couple |
| 4 | (255, 41, 69) | (66, 13, 0) | marié |
| 5 | (154, 63, 159) | (35, 0, 66) | ex |
| 6 | (148, 33, 79) | (24, 0, 4) | divorcé |
| 7 | (255, 96, 143) | (12.9, 5.4, 0) | béguin : jamais montré |
| 8 | (200, 20, 20) | (15, 3, 7) | dispute |
| 9 | (255, 176, 87) | (0, 21, 24) | famille |
| 10 | (122, 99, 0) | (23, 12, 0) | ex-ami |

Champ de la page : bleu de `WabeFrameBase` d'`Island_RelationGraph_01`, (146, 190, 229) → (161, 205, 244) avec le motif.

Cartes de relation : Connaissance et Ami vérifiés. **Déduit des teintes, à vérifier :** amour, mariage, ex, divorce, ex-ami, famille.

## Carte de l'île
Couleurs des sols mesurées à l'exécution, jamais écrites dans le code (relevé de la 1.0.4 de base, pour contrôle) :
`Water` `#9DD6CB`, `Grass` `#9BB63B`, `Concrete` `#EAE4DD`, `Beach` `#FFDC93`, `Clover` `#BDD34B`, `Asphalt_Road` `#626267`,
`Soil` `#F5D675`. Image de 2400 × 1600 (20 px par case) ; petite carte de la fiche à 12 px par case.
Depuis la 0.7.0, les modèles du jeu la remplacent dès qu'ils sont dessinés ([ASSETS](ASSETS.md), « Modèles du jeu »). Carte rapide, montrée avant :
le jeu n'a pas de carte 2D, elle est reconstruite (`island_map.cpp`), dans cet ordre :
1. **Mer** : `#80C1B8` → `#4F8EB9` → `#3D6EA0` (capture, voir ASSETS.md) selon la distance en cases à la première case qui n'est
   pas `Water` ; seuils 0,5 + 2 et 2,5 + 7 cases (**à nous**).
2. **Rivage** : ligne de niveau d'un champ lisse (B-spline cubique des cases : `Water` 0, `Seaside` 0,45, le reste 1), seuil 0,42.
   Au-dessus le sable (texture de `Beach`), en dessous une bande de sable mouillé (× 0,82) puis l'écume `#D2E3E4`. Aucune ondulation
   inventée. Valeurs du champ, du seuil et des bandes **à nous**.
3. **Sols de terre**, par `Priority` croissante : texture `Tex/<AlbedoTextureName>` ramenée à la couleur de l'icône avec la moitié
   de son contraste, une répétition pour 4 cases (**à nous**) ; bords par les masques du jeu (`Edge0N_*_Msk`) sur la grille décalée
   d'une demi-case (probable). Seuls les sols des 4 cases d'une tuile y sont posés. Alpha (m − 0,08) / 0,12, bande grise du masque
   assombrie de 28 % (le jeu la biseaute avec ses `_Nrm`) : **à nous**.
4. **Murs** entre terre et bas de l'île (`IsLowland`) : rebord `#CED3DF` 0,12 case, face `#B1BDCF` 0,30 case au sud et 0,07 sur les
   côtés, écume 0,08 case au pied dans l'eau, ombre douce 28 % (0,55 case au sud, 0,25 à l'est, flou 0,12). Couleurs mesurées,
   épaisseurs et ombre **à nous**.
5. **Objets** (icônes), ombre de contact elliptique 16 % (**à nous**) ; la fontaine est découpée dans `FacilityFountainPark_Large`
   (700, 87)–(1220, 720), sur 3 cases (**cadrage à nous**). Puis les bulles des maisons.

Sol inconnu, `UGC` et `RoomInvalid` (ni texture ni icône) : hachures à 45° (2 px sur 8, `#989898` sur blanc), sans légende. Cela
n'imite pas le jeu : c'est le signe « indisponible » du companion. Texture illisible : couleur unie de l'icône.

## Pistes à vérifier
Relevées par un kit d'interface de fans (aucune licence, donc mesures à refaire, rien à copier) :

| Élément | Valeur annoncée |
|---|---|
| Rouge principal, rayures | `#FF2400`, `#FF0700` |
| Sélection | `#FFC700` |
| Orange, onglet | `#FF8800`, `#FFB330` — remplacé par la mesure ci-dessus ; `#FFB330` = les nombres linéaires du jeu non convertis |
| Crème clair | `#FFEFD7` |

## Invariants
- Un seul thème clair, une seule table de jetons : aucune couleur en dur dans une page finale.
- Police du jeu. Icônes du jeu, ou dessins originaux dans le même langage graphique.
- Surface tactile minimale : 80 px sur le canevas de 1240 × 1080, à valider en main.
- Information jamais portée par la couleur seule.
