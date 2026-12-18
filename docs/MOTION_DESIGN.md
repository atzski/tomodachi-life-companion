# Animation

## Principe
Reproduire ce que fait le jeu, pas une approximation élégante. Deux sources, par ordre de confiance :
1. **Les fichiers BFLAN**, qui contiennent les images clés et les courbes exactes. `botw_layout_fx.h` d'Eden Duo sait déjà en jouer.
2. **Des vidéos à 60 FPS**, mesurées image par image, pour ce qui est calculé par le code du jeu.

Aucune sinusoïde générique ni valeur « au jugé ».

## Moyens offerts par Eden Duo
| Besoin | Moyen |
|---|---|
| Transition de page, apparition | Natif, courbes simples seulement |
| Rebond, écrasement d'un bouton | Échelle et position publiées par le module, calculées depuis la courbe du jeu |
| Bordure ondulée | Boucle de N vues rendues une fois, puis alternées par `src_bind` |
| Mise en page animée complète | Rendu BFLYT/BFLAN par le module, vues en cache |

À éviter : produire une image par vue en continu. Chaque image livrée repeint toute la page.

## Budget
Cache d'images : 64 Mio. Une vue RGBA de 600 × 300 pèse 0,7 Mio, donc 24 vues font 17 Mio.
Découper les bordures en bandes plutôt que rendre le panneau entier.

## Valeurs relevées dans le jeu
Source : BFLAN et BFLYT de la RomFS de base, lus avec `tools/romfs_inspect.py`. Durées en images du fichier ;
cadence de 60 par seconde **supposée**, à confirmer par vidéo.

### Contour ondulant des dialogues (`Common_DialogBase_00`)
Ce n'est pas une sinusoïde. Le nuage est un masque fixe (1530 × 965) dont les bords sont déplacés par une texture
de déformation en étoile (`Indirect_Balloon`) qui **tourne** derrière lui.

| Piste | Valeur | Boucle |
|---|---|---|
| Rotation de la déformation | 0 → −360°, linéaire | 1000 |
| Étirement U de la déformation | 1 → 1,5 → 1 | 1000 |
| Amplitude (matrice indirecte) | 0,01 ; 0,01 | fixe |
| Rotation du masque | 0 → 1 → 0° (pic à 51) | 200 |
| Décalage V du masque | 0 → 0,01 → 0 | 500 |
| Échelle de l'ombre, X puis Y décalé de 50 | 1 → 1,01 → 1 (pic à 52) | 100 |

### Bouton principal (`Button_Main_00`, 680 × 180)
| État | Durée | Échelle X | Échelle Y | Texte, Y |
|---|---|---|---|---|
| Sélection | 2 | 1 → 1,05 | 1 → 1,05 | 4 → 5 |
| Validation | 18 | 1,05 · 1 (3) · 1,13 (6) · 1,05 (12) | 1,05 · 1,03 (5) · 1,05 (12) | 5 · −10 (2) · 11 (6) · 4 (8) · 9 (10) · 4 (12) |
| Désactivé | 1 | — | — | opacité 128 |

La validation change aussi de masque à l'image 2 (`BtnMain_00` → `01`) et déforme le bord : 0,1 (3) · −0,05 (6) · 0,01 (9) · 0 (10).
En boucle, la déformation du reflet défile d'un tour toutes les 60 images.
Interpolation : Hermite cubique, avec les pentes du fichier. Les valeurs du kit de fans étaient fausses.

### Autres
| Animation | Durée | État |
|---|---|---|
| Entrée de la fiche d'habitant (`ProfIn`) | 10 | Opacité 0 → 255, adoucie. Appliqué |
| Vague du fond (`Common_MenuBGPa_00`) | 1000 | Masque et déformation glissent d'un tour ; amplitude X 0 → 0,1 → 0 et Y 0 → 0,15 → 0 toutes les 500. Comparé à 8 captures de « Liste des habitants » : 60 images/s, contour à 0,35 px en moyenne, 1 px au pire |
| Changement de liste (`ListSwitchOut` puis `ListSwitchIn`) | 4 + 6 | Voir ci-dessous. Appliqué aux onglets et aux catégories d'objets (0.6.0), à mesurer sur le Thor |
| Ouverture de dialogue, notification | ? | À relever |

### Changement d'onglet : le `ListSwitch` du jeu
Entre deux onglets, le jeu n'a pas de « vague ». Il en a une pour entrer dans un lieu et en sortir : `Menu_ShopFade_00`, oubliée ici jusqu'à la 0.9.1 (son nom ne contient ni « Wipe » ni « Wave »).
**Depuis la vague (section suivante), ce fondu ne sert plus qu'avant l'arrivée des images de la vague, ou sans elles.** Les catégories d'objets le gardent.
Les menus qui emploient notre barre (`Button_CategoryText_00` : `MiiEditor_VoiceBase_00`, `UGCEditor_DlgColor_00`) effacent seulement le contenu, puis le font réapparaître. `Menu_Item_00` fait de même sur `N_ListInOut_00`, sans le papier `P_Bg_00` ni la barre de catégories.
Opacité image par image (Hermite, arrondi au plus proche), dans `src/transitions.h`, vérifiée par `tests/test_transitions.inc` :

| Courbe | Clés (image, valeur, pente) | Images 0 → fin |
|---|---|---|
| Barre de catégories, sortie | (0, 255, 0) (4, 0, −63,75) | 255, 227, 159, 76, 0 |
| Barre de catégories, entrée | (0, 0, 42,5) (6, 255, 0) | 0, 48, 104, 159, 208, 242, 255 |
| `Menu_Item_00`, sortie | (0, 255, 0) (4, 0, 0) | 255, 215, 128, 40, 0 |
| `Menu_Item_00`, entrée | (0, 0, 0) (6, 255, 0) | 0, 19, 66, 128, 189, 236, 255 |
| `ProfIn` | (0, 0, 0) (10, 255, 0) | 0, 7, 27, 55, 90, 128, 165, 200, 228, 248, 255 |

Mise en œuvre (notre choix) : l'hôte teinte une image par `tint_colors[valeur de tint_bind]`. `tools/build.py` (`inject_fx`) donne aux images du contenu `"tint_bind": "ui.fx"` et une table de 256 opacités, au moment du paquet (D20) ; le manifeste source ne change pas. Restent fixes : fond, barre d'onglets, en-tête, titre, icônes des catégories, `inv.paper`, préchargements. Tant que `ui.fx` n'est pas publié, l'hôte garde la teinte d'origine.

Branchement (`src/module.cpp`, `PublishSwitch` ; testé par `tests/test_switch.inc`) :
- Les onglets, une maison de la carte, le centre des relations et le bouton « Carte » passent par le module (action `tab`, `StartTab`). Le contenu suit la sortie de la barre de catégories ; à l'image 4 (opacité 0), le module publie `nav.tab`, et les `page_binds` du manifeste tournent la page **sans transition de l'hôte** (`"transition": "none"`). L'entrée commence quand `__page` montre la page demandée.
- Objets : une catégorie efface seulement les cases (`inv.fx`, courbes de `Menu_Item_00`) ; la catégorie, le papier et le nombre changent à l'image 4. La barre montre la nouvelle catégorie dès le toucher. `inv.sort` suit le contenu (`ui.fx`), pas la catégorie (notre lecture : il n'est pas dans `N_ListInOut_00`).
- Fiches : leur propre opacité, multipliée par celle du contenu (`PublishAlpha`).
- Un nouveau toucher pendant la sortie change seulement la destination ; pendant l'entrée, la sortie repart de l'opacité courante, jamais plus claire.
- Choix à nous : si la page n'a pas tourné 300 ms après le toucher (`page_binds` attend qu'aucun doigt ne touche l'écran), le contenu revient à 255 ; la page tourne ensuite sans fondu. La vague du fond s'arrête pendant le changement, puis reprend où elle était.
- 60 images/s : l'hôte ne republie à chaque image que si une page ou un groupe animé bouge (`mod_redraw.cpp:909-911`). Un widget invisible de 2 × 2 px (`fx.beat`, groupe `anim` sur `ui.beat`, 120 ms) est relancé toutes les 120 ms pendant le changement. C'est un détournement du mécanisme des groupes : à revoir si l'hôte change.

### La vague qui change la page : `Menu_ShopFade_00`
L'écran d'entrée d'une boutique du jeu. Deux rideaux se ferment, un du bas, un du haut (le même groupe tourné de 180°) ; chacun a une couche foncée derrière, une claire imprimée devant, et leurs bords
s'emboîtent. Quatre vagues hautes deviennent une longue vague plate. `In` ferme, `Out` ouvre, `ExitIn` ferme de la même façon en sortant. Preuve : capture du 16 décembre 14 h 47 min 00 (sortie des
intérieurs), fond et motif à 3 niveaux sur 255 au plus des couleurs calculées.

Clés (image, valeur, pente), 60 images/s, relevées dans les `.bflan` ; calculées par `src/page_wave.*`, vérifiées par `tests/test_wave.inc` :

| Quoi | `In` | `Out` |
|---|---|---|
| Couche de derrière, y (`P_BtmBG_00`) | (0, −693,11, 49,5079) (20, 0, 0) | (10, 0, 0) (21, −527,01, 0) |
| Couche de devant, y (`P_Btm_00`) | (0, −960, 37) (20, −220, 7,5003) | (0, −220, 7,5003) (20, −659,99, 0) |
| Opacité (`N_BG_00`) | (0, 0, 36,4286) (7, 255, 12,75) | (18, 255, 0) (20, 0, 0) |
| Noir sur la page (`P_Black_00` × 100/255) | (0, 0, 3,3553) (10, 255, 7,9688) | (12, 255, 0) (20, 0, −5,3125) |
| Derrière, masque : v ; échelle u ; échelle v | (0, 0,51, 0,0158) (20, 0,81, 0) ; (0, 4,25, −0,165) (20, 0,95, 0) ; (0, 0,25, 0,025) (20, 0,75, 0) | 0,81 ; (0, 0,95, 0) (10, 2,0058, 0) (20, 0,95, 0) ; 0,75 |
| Force de `Indirect_Wave` | 0,2 | (0, 0,2, 0) (20, 0, 0) |

Le masque (`LoopWave_00^s` en bas, `LoopWave_01^s` en haut) est projeté en pixels du panneau, pas étiré. Les rideaux se touchent de l'image 13 de `In` à l'image 13 de `Out` (calculé sur les masques).

Déroulement (`src/module.cpp`, `FollowWave`) : les rideaux se ferment ; fermés et montrés un tick, la page tourne ; ils s'ouvrent quand la nouvelle page a ce qu'elle ouvre.
- **Partout** : boutiques, construction, créations, news, fiche qui suit, retour, onglets. Pas le logo du départ, dont la sortie est celle du jeu.
- **Entre deux onglets**, elle va deux fois plus vite et passe sous la barre, qui reste lisible et touchable.
- **News** : elle se ferme sur le jaune uni d'où part la transition du jeu, et laisse la place à celle-ci.
- **Attente sous la vague, bornée** : 0,4 s pour une page d'onglet ; 1,5 s pour une autre, qui montre ensuite son fond comme avant.
- **Interruption** : revenue avant d'être fermée, elle repart en arrière et aucune page ne tourne. Un autre choix change seulement la destination ; pendant l'ouverture, elle se referme d'où elle est.
- **Doigt posé** : l'hôte retient la page ; après 0,3 s la page présente est découverte, et l'autre vient quand le doigt se lève, sans vague. Une page voulue par le jeu est redemandée sans vague.
- **Toucher** : avalé seulement quand rien n'est visible (rideaux fermés), jamais pendant la fermeture ni l'ouverture.
- Écran du bas caché plus de 0,25 s : ce qui bougeait est fini. À 30 images/s, une image sur deux, même durée.

Durées sur PC, module entier et hôte simulé : onglet 0,33 à 0,40 s (fondu d'avant : 0,2 s environ) ; entrer ou sortir 0,43 à 0,57 s, dont environ 0,1 s fermée. **Pas mesuré sur le Thor.**

À nous : le logo du lieu n'est pas dessiné (la vague serait plus longue) ; une seule forme de bord pour les deux couches (quelques pixels d'écart dans le jeu) ; le motif suit le rideau et s'efface à 96 px
du bord ; `Out` part de l'image 5 et va deux fois plus vite tant qu'il est fermé ; la vague des onglets et des news, au jaune et au motif de `Common_FadeWipe_00`, dont la couche foncée est la claire de la nourriture.

### Fiches, relations et pressions (0.7.0, pas encore vues sur le Thor)
Courbes dans `src/motion.h`, chacune avec le nom de son `.bflan` ; nos choix y sont marqués « Ours ». Numéro d'image : arrondi au plus
proche, en microsecondes. Jusqu'à la 0.6.0, deux troncatures donnaient 0, 0, 1, 3, 3, 4, 6… : images sautées ou montrées deux fois.

| Mouvement | Images | Source | À nous |
|---|---|---|---|
| Fiche de lieu ou d'objet : opacité, échelle 0,8 → 1, voile 0 → 200 | 10, et 10 pour fermer | `Menu_ItemBookInfo_00` In / Out | le voile s'arrête à y 948 |
| Objet suivant | sort 4, entre 4 | `Menu_ItemBookInfo_00` | 66 px au lieu de 100 ; « précédent » en miroir ; fenêtre et trait fixes |
| Flèche au bout de la liste | 6 | `Common_ArrowPage_00` Invalid | — |
| D'une fiche d'habitant à l'autre | 4 puis 6 | `ListSwitch` | l'employer ici |
| Relations ↔ goûts | 10 | `MiiTouch_MiiProfile_00` FoodListIn / Out | reprise au milieu (`FoodTurn`) |
| Bulle d'un vêtement | `Balloon_Message_00` In / Out | idem | pivot en bas au centre |
| Onglet pressé | 12 | `Button_CategoryText_00` Decide (x) | le même facteur en y |
| Catégorie pressée, 1 → 0,8725 → 1 | 4 | `Button_CategoryIcon_00` Select, Decide | l'orange vient à l'image 2 |
| Tri | comme une catégorie | `Menu_Item_00` ListSort | échelle de 2 % non reprise |
| Première arrivée du contenu | 10 | `Common_MenuBG_00` In | — |
| Bouton « Carte » | part à l'image 12 | `Button_Main_00` Decide | couper la fin immobile |
| Fiche de paire | entre 8, sort 4 | `Island_RelationGraph_01` InRG / OutRG | — |
| Recentrage sur un voisin : trajet et taille des deux visages | 20 | `Island_RelationGraph_01` SizeChange | — |
| Toile pendant ce trajet | part 0–5, revient 15–20 | PositionChange (première moitié), SizeChange (`N_MiiName_00`) | les réunir |
| Recentrage sans lien entre les deux | part 4, revient 8 | `Island_RelationGraphMulti_00` OutRG / InRG | — |
| Anneau orange : 1 ; 0,95 ; 1,08 ; 1 | 0, 3, 6, 12 | — | tout |
| Montée et descente de la toile | 88 px en 8, pentes nulles | — | tout |

La toile ne change d'habitant qu'à l'opacité 0. Si la nouvelle n'est pas arrivée, les deux visages attendent à leur place, 3 s au plus.

### Pages de la 0.8.0 (pas encore vues sur le Thor)

Bâtir :

| Mouvement | Source |
|---|---|
| Outils de la pièce tenue | `Island_Edit_01` : `InToolMulti` (50 px, 6 images), opacité `InTool` (6) et `OutTool` (4) |
| Sortie des outils | glissement de `InToolMulti` retourné, sur les 4 images de `OutTool` (à nous) |
| Pièce posée, retirée | échelle des bulles du jeu (`BalloonInScale`, `BalloonOutScale`) ; fondu de sortie à nous |
| Pièce tournée, poussée, lâchée | `TabPress` |
| Rayons à la place des cartes du bac, et retour | `ListSwitchOut` (4) puis `ListSwitchIn` (6) |
| Pièce lâchée qui rejoint ses cases | 0,4 du reste à chaque tick (à nous) |

Boutique : Courbes existantes (`motion.h`, `transitions.h`) : fondu du papier à l'entrée et d'une boutique à l'autre, sortie
puis entrée de la liste, pression sur une catégorie, carte d'article identique à celle de la page Objets.

Atelier : onglets `ListSwitchIn` 6 images, `Out` 4 ; entrée et sortie du modèle `AtelierMenu`, 10 et 8 images ; glissement des curseurs à nous.

### 0.9.0 (un premier essai sur la console, rythmes non mesurés)
| Mouvement | Images à 60/s | Source |
|---|---|---|
| Bulle : dessin suivant | 5, quatre dessins | `Balloon_Icon_00`, texture de `P_Trouble_00` (la cinquième n'est jamais atteinte) |
| Bulle et son ombre : souffle 1 ; 1,04 ; 1. Le trait garde sa taille | 80, par pas de 5 | `Loop`, `P_BalloonLoop_00` |
| Bulle : deux points qui montent de la tête en grandissant, à un demi-tour l'un de l'autre | 80, par pas de 5 (60 par seconde dans le jeu) | `Loop`, `P_S_00` et `P_S_01` |
| Bulle : montée de 6 unités sur 128 | 160 | `Loop`, `N_BtnLoop_00` |
| Traits : clignotement ; trois longueurs, une par clignotement | 30 (opacité 0 à 5, pleine jusqu'à 20, finie à 25) ; invitation 45 (5, 35, 40) ; échelle 1,1 puis 1 de 8 à 15 | `Common_MiiAttention_00`, `Type` et `Loop` ; le gonflement des traits violets n'est pas repris |
| Bulle : entrée, sortie | opacité 10 et échelle 20 ; sortie 4 | `BalloonIn`, `Out` |
| Marche, attente | 32 par pas ; vitesse tirée de la foulée, pour que les pieds ne glissent pas | `Model/AnimationProduct` |
| La carte glisse vers l'habitant, et revient | 20 | `Island_RelationGraph_01` SizeChange |
| Petite carte | comme les fiches de lieu | `CardAlpha`, `CardScale` |
| Icône d'attente | entrée 5, boucle 58, sortie 5 ; après 12 images d'attente (à nous) | `Common_LoadingIcon_00` |
| Fiche qui suit | `ProfIn`, sans montrer la fiche d'avant quand la page vient de tourner | `ListSwitch`, `ProfIn` |
| Bulles au retour sur l'île | 10 images après la page (à nous), puis `TabIn` | mesuré sur notre modèle de l'hôte : les figures manquent 2 à 8 images |
| Page ouverte à la main qui n'a pas ses images | la sortie attend 350 ms au plus ; page tournée par le jeu : 1 s au plus | à nous |

La bulle s'arrête comme la vague pendant qu'autre chose bouge.

**0.11.1.** Places, sens et arrêts sont ceux du jeu, lus 15 fois par seconde (D40). Marche mesurée : 1,40 unité par seconde, 0,7 case. À nous : 150 ms de retard pour glisser entre deux lectures, 0,75 case pour un saut, 2 s avant d'oublier.
Sortir : la bulle joue `Out` (4 images), puis la carte sans le repère et la figure devant la porte arrivent ensemble, environ 0,3 s après (mesuré sur PC avec notre
modèle de l'hôte). Rentrer, seulement à une nouvelle sauvegarde : la figure disparaît quand le repère arrive ; aucun trajet n'est joué.

### Les news
- **Globe** : un tour en 360 images (6 s), d'après `Event_NewsTelop_00_Wait`, où le globe de l'insigne avance d'un méridien sur dix en 36 images. L'axe (penché de 22°, incliné de 34°) est ajusté sur les neuf dessins `NewsLogoAnime_00` à `08`. 180 images, 30 par seconde, sans raccord visible.
- **Lignes de lumière** : `W_BlurLine_09`, `07` et `08`, clés `tx` de `Event_News_00_Loop` (1100 images, 18,3 s), à l'échelle 0,7. La dernière clé de `09` vaut 6334 dans le fichier et saute de 21 px : remplacée par 6355, à nous.
- **Entrée** : la transition oblique de `Event_NewsFade_00`, `MotionFadeIn` (40 images) puis `MotionFadeOut` (12), sur le fond jaune commun. Le bleu couvre tout à l'image 32 et cache le chargement, 2,5 s au plus ; au-delà le studio paraît avec le globe arrêté, qui part dès que ses images sont là. Couleurs : les dégradés de `P_MotionFade_00`, `04`, `12` et `13`, sans leurs calques d'ombre. Largeur des bandes claires : à nous.
- **Sortie** : comme les autres pages. L'hôte tourne la page d'un coup : la transition du jeu ne pourrait couvrir que la page quittée, pas la suivante.

### Le logo du départ
Source : `Layout/Common_Title_00`, animation `RegularIn` (360 images à 60 par seconde) et `Out` (10). Code : `src/logo_page.cpp`.
Chaque courbe garde ses images et ses pentes ; seuls les départs sont rapprochés (à nous).

| Élément | Courbe du jeu | Départ dans le jeu | Départ chez nous |
|---|---|---|---|
| Ballon | opacité 0 à 255 en 40 | 0 | 0 |
| Ballon, gonflement | 1, 1,02 à 12, 0,99 à 36 (retour à 1 en 50 : à nous) | 40 | 14 |
| « Tomodachi », 9 lettres | opacité en 8 ; échelle 1, 1,2 à 12, 1 à 36 ; monte de 46 px | 42, puis toutes les 10 | 14, puis toutes les 2 |
| « Life », 4 lettres | les mêmes, sans la montée | 148, puis toutes les 10 | 35, puis toutes les 2 |
| Rebond du titre et du sous-titre | -46, +18, -18, 0 à 0, 20, 36, 50 | 228 | 48 |
| Signe vert | 45° puis 0°, deux pulsations | 260 et 278 | 80 et 98 |
| Sortie | 255 à 0 en 10 | — | une fois le jeu vraiment commencé et la carte là, 126 images au plus tôt |

Pendant l'attente : toutes les 223 images (la boucle de « Appuie sur A », `BtnLoop`), les lettres remontent l'une après l'autre avec leurs courbes
d'entrée, puis le signe bat ; 72 images de mouvement, immobile entre deux. Ce rejeu est à nous.

À nous : l'échelle 1,25 ; le mot « Companion » (police du jeu, lettres épaissies, contour, pois et rayures proches du logo du projet, qui n'est ni
lu ni empaqueté) ; la place du signe.

### Appui des boutons
| Bouton | Courbe |
|---|---|
| Retour, construire, boutique, montrer sur la carte | `Button_CategoryIcon_00` (`ShelfPress`) |
| Tri, carte de la maison | `Button_CategoryText_00` (`TabPress`) |
| Flèches d'une fiche | `Button_PageTurn_00 Decide` : 1, 0,9 à 2, 1 à 8 (`ArrowPress`) ; rapprochement à nous |

Une action refusée n'enfonce rien. Ce qui ouvre une fiche ou s'allume aussitôt n'a pas d'appui de plus.

## Validation
Superposer la vidéo du jeu et celle du companion à 60 FPS. Écart toléré : une image sur la durée, 2 px sur la position.
Prévoir une option « animations réduites ».

## Sons
Eden Duo n'a pas d'API audio : le module ouvre sa propre sortie (AAudio, `src/sound_player.h`) et joue onze sons lus dans le jeu (`src/sounds.cpp`). Pas encore entendus sur le Thor.
