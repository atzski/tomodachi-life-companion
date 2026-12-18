# Écrans

Canevas 1240 × 1080. Les quatre onglets (0.6.0, D16) restent visibles. Pas de centre de notifications (D22).

| Écran | Contenu | Données |
|---|---|---|
| **Île** (défaut) | Titre « Île <nom> » et argent en haut, carte sur toute la largeur | Terrain, objets : prouvés. Positions : recherche |
| **Habitants** | Liste, fiche, satisfaction, humeur, logement | Sauvegarde |
| **Relations** | Un habitant au milieu de ses liens (choisi dans la liste), fiche de paire au toucher. Filtres : à faire | Sauvegarde |
| **Objets** | Inventaire, idées de cadeaux selon les goûts **découverts** | Sauvegarde |

## États globaux
| État | Affichage |
|---|---|
| Pas encore de sauvegarde | Invitation à sauvegarder, sans valeur factice |
| Sauvegarde illisible | Dernier état sain s'il existe, sinon message |
| Version du jeu non prise en charge | Message clair, aucune donnée |
| Donnée absente | « Indisponible » |

## État en 0.5.0 (remplacé par la mise en page 0.6.0 ci-dessous, D16)
- **Île** : liste à gauche, vraie carte (sols mesurés, icônes, maisons et bulles) ; toucher un habitant ou sa maison ouvre sa fiche.
- **Habitants** : liste et fiche complète (plats, estomac, tenue, âge, logement) ; bouton Carte vers la page Île.
- **Relations** : comme ci-dessus, sans filtre.
- **Objets** : huit catégories du jeu, objets en stock seulement ; Créations pas encore lues. Pas d'idées de cadeaux.
- **Plus** : anti-spoiler activé, jeu et sauvegarde en lecture seule, mention « non officiel ». Aucun réglage, boutique ni collection.
- Barre d'onglets en bas (y 948 à 1080), tout le contenu au-dessus. Pas de notifications.

## Le journal de l'île (page `journal`, pas encore essayé sur la console)
Bouton rond au livre du jeu (`IconCatBook`), à gauche de celui du bâtisseur, ou à sa place s'il n'est pas là. Le point rouge du jeu : du nouveau depuis la dernière ouverture.
Lignes de 1160 x 104, la plus récente en haut, par jour, ou sous deux dates (« 16 – 19 décembre ») quand la sauvegarde ne dit pas l'heure : visages cerclés de la couleur du lien, noms, mot du jeu (« Amis », « Mariés », « Niv. 4 »...), plat ou bâtiment avec son icône.
Vide : le livre pâle, sans texte. Toucher une ligne : le Mii en haut (sa fiche en bas si le jeu ne peut pas y aller) ; le deuxième visage : le deuxième Mii ; un bâtiment : la carte. Un parti : silhouette et nom gardé.

## Les outils de création de Mii (page `mii`, pas encore essayée sur la console)
S'ouvre seule sur l'éditeur de Mii du jeu (D42), et reste 30 s quand un dialogue le cache. Jamais ouverte par le joueur. Aucun mot à nous : icônes et textes du jeu.
- En haut, les dix parties (114 px, `x` 32 + 118·i). Orange : ouverte ; ambre : en chemin.
- À gauche, le visage du début `[30, 160, 440, 766]` ; un doigt dessus : celui de maintenant.
- À droite `[500, 160, 710, 780]`, selon la partie ouverte : cinq rangées de réglages (bouton, nombre de pas, bouton), les couleurs de peau (2 × 7), ou la grande palette (10 × 10, rangée et colonne de la couleur demandée en ambre).
- Le bouton aux quatre tuiles montre les 16 personnalités, avec les visages de ceux qui les ont. En toucher une donne les réglages du jeu les plus proches. Cette vue s'ouvre aussi sur l'écran de personnalité du profil, en lecture seule.
- En bas, « Défaire », seulement quand le jeu le permet.

## Les outils de dessin (page `dessin`, jamais essayée)
S'ouvre seule sur l'écran de dessin du jeu, à l'atelier ou pour le maquillage d'un Mii (D38) : dix outils, les neuf couleurs telles que lues en haut, annuler et rétablir. Orange : en service ; ambre : en chemin ; pâle : refusé par le jeu.
Aucun texte. Mode simple : annuler et rétablir seulement. Elle reste 30 s quand un dialogue ou le plein écran cache la barre, boutons pâles.

## « Aller voir » en 0.10.0 (pas encore essayé sur la console)
- Toucher un habitant sur la carte ouvre sa petite carte, et le jeu va à lui. Le bouton rond à côté de « Fiche », et celui du portrait sur la fiche entière, le refont. Son dessin est celui de la liste des Mii du jeu.
- Le jeu est ailleurs (menu, boutique, dialogue) : le bouton fait le son de refus, rien n'est enfoncé. Deux habitants du même nom : pas de bouton.
- **Bulle suivante** (carte, en bas à gauche) : le signe de la liste des Mii et un chiffre. Absent si personne n'a de bulle ; après la dernière, on recommence.
- **Fiche** : l'estomac ouvre les plats, le bouton de tenue les vêtements. Le jeu montre la liste, rien n'est choisi pour le joueur. **Fiche de paire** : le bouton du milieu prend l'autre habitant en main.
- **Construction** : stock par catégorie, puis pavé, tourner, placer, ranger, défaire ; pâle quand le jeu ne le permet pas. Une maison en main n'a pas de retour. Le pavé a de vraies diagonales.
- **Boutiques** : toucher un article y mène le curseur, par la croix seule.
- **À essayer d'abord** : un habitant depuis la carte, jeu sur l'île ; puis la construction ; puis une boutique.
- **Liste Y, prouvé** (mise en page `Menu_MiiList_00`, une capture) : 6 cases par rangée, x = 310 + 260 i ; nom sous le curseur seulement, encre, puis ambre une fois choisi ; un Mii chez lui : le jeu entre dans sa maison.
- **Pas prouvé, réglages nommés dans `src/mii_list.h`** : ordre (celui de la sauvegarde sur une capture de 6), effet de ZL et ZR, bouts de rangée, durées, Mii dehors. Rouverte, la liste commence sur l'habitant suivi (film) ; sinon la case est lue.

## Ce qui change en 0.9.2 (pas encore essayé sur la console)
- Tous les changements de page passent derrière une vague à la couleur du lieu ; entre deux onglets, jaune, sous la barre ([MOTION_DESIGN](MOTION_DESIGN.md)).
- **Île** : au retour, les habitants restent debout jusqu'à ce que leurs images soient là, puis marchent ; les bulles viennent après eux.

## Ce qui change en 0.9.1 (vu en partie sur la console)
- **Île** : qui est dehors dans le jeu est à la même place en bas, avec sa bulle s'il en a une (0.11.1). Les autres : repère sur la maison, bulle contre son bord en haut à droite.
- Toucher le repère ou la bulle (8 px de marge, à nous) : la carte glisse vers la maison et la petite carte s'ouvre, comme pour un marcheur. Le plus proche du
  doigt l'emporte. Toucher la maison : la fiche entière, comme avant. Logement partagé : le repère désigne le premier habitant resté, la bulle le premier qui en a une.
- La bulle finit pendant la visite : l'habitant sort devant sa porte et attend, la petite carte reste. Il rentre, à une nouvelle sauvegarde : la carte glisse vers sa maison.
- **Fiche ouverte par le jeu** : une seule pièce, le plus souvent une tenue entière, occupe la place de quatre (286 px).
- **Nourriture** : ni estomac ni plat à montrer, le visage est au milieu de sa carte.
- Tant que la carte en modèles et ses figures ne sont pas là, un repère ouvre la fiche entière.

## Ce qui s'ajoute en 0.9.0 (vu en partie sur le Thor : [PROGRESS](PROGRESS.md))
- **Île** : habitants qui marchent (64 px au zoom 2, bulle de 28 à 52 px selon le zoom). Toucher l'un d'eux, 60 px de large au moins : la carte glisse au zoom 3
  et la petite carte (caractère, nom, bonheur, estomac, bouton « Fiche ») s'ouvre du côté opposé. La fermer : toucher à côté. La fiche ouverte depuis elle a une
  flèche sur son bouton « Carte ». Icône d'attente du jeu tant que la première carte n'est pas là. Lumière du matin, du jour, du soir ou de la nuit.
- **Habitants**, fiche ouverte à la main : bulle de pensée sur le portrait et dans la liste ; plus de ligne « A quelque chose à te dire ».
- **Habitants**, fiche ouverte par le jeu : nom, grande carte du logement, tenue agrandie, relations à partir de la quatrième. Avec trois relations ou moins,
  la carte prend toute la hauteur.
- **News** : neuvième page, plus bas.
- **Langues** : tous les écrans dans les 13 langues du jeu. Valeur inconnue de la fiche : « - ».

### Les news (page `news`)
Quand le jeu montre ses news, l'écran du bas passe sur la page `news` : le logo du jeu au milieu, son globe qui tourne derrière les lettres, dans le décor du studio. Aucun texte de la news, aucun contrôle de plus : seulement l'icône de retour et le cadenas, comme sur les autres pages sans onglet. À la fin, retour au dernier onglet. Aucun son de notre part.

Tout est lu dans le jeu du joueur : le globe (`Tex/MiiNewsGlobe_Body_Alb`, la texture du modèle `MiiNewsGlobe`), les lettres (`NewsTitle_00`), le mur, ses anneaux, ses lignes de lumière et le pupitre (`Layout/Event_News_00`), le reflet du bord (`NewsEarthLight`, `Event_NewsFade_00`).

À nous : la taille et la place du globe, l'échelle des anneaux (0,7), la hauteur des trois lignes, la bordure bleue des lettres, l'ombre et la lumière douces du globe, le recadrage du mur sans la chaise ni l'ordinateur, son bleu plus profond vers le pupitre (d'après les captures).

Sans la texture du globe, le studio et les lettres paraissent quand même après 6 s ; sans les fichiers du studio, il reste le fond commun et le retour.

## Ce qui s'ajoute en 0.8.0 (vu en partie sur le Thor)
Huit pages alors (onze en 0.11.0, avec `news`, `journal` et `dessin` ; douze en 0.12.0, avec `mii`) : `logo`, les quatre onglets, puis `batir`, `boutique` et `atelier`, sans onglet. Les onglets sont resserrés à 270 px : le cadenas
est à la même place partout, sauf sur le logo. L'icône de retour `[26, 952, 108, 116]` remplace les onglets et ramène au dernier.

| Page | S'ouvre seule | À la main |
|---|---|---|
| `batir` | mode construction ou boutique d'extérieur reconnus | bouton rond de la carte, si l'île a déjà été modifiée ; bouton de la boutique d'extérieur |
| `boutique` | papier d'une boutique (nourriture, vêtements, intérieurs) **et** porte-monnaie reconnus | bouton de la fiche d'une boutique |
| `atelier` | jamais : l'éditeur de Mii a le même papier | Objets, catégorie Créations ; fiche de l'atelier |

**Logo.** Première page du manifeste. Fond jaune uni, puis le logo dès que ses 29 images sont toutes là, puis l'île en fondu.
- Durée : 2,1 s au moins, 6 s au plus (comptées depuis le premier tick), puis 10 images de sortie. Sans ses images : abandon à 3 s.
- Un toucher le fait sortir ; avant le logo, il mène tout de suite à l'île.
- Si l'hôte ne tourne pas la page (doigt posé), le logo reste invisible et ne revient pas.

**Bâtir.** Réel en orange, prévu en bleu, refusé en rouge. Bac : le stock d'abord, puis ce que le joueur a découvert. Toucher pose, glisser
déplace, toucher la pièce la tourne ; flèches, couleur, retirer, annuler, mesurer, marquer prise, quadrillage, aperçu. Zoom jusqu'à 5.
- Carte `[20, 12, 1200, 836]`. Outils en y 862 à 946, touches de 84 × 84 (5 mm sur le Thor) : annuler et refaire à gauche, la pièce au milieu,
  la corbeille seule, les vues à droite.
- Bac : le bouton allumé montre le rayon courant ; il ouvre les sept rayons à la place des six cartes, et le choix les referme.
- Pièce tenue : un point sur chaque case libre jusqu'au prochain obstacle (12 au plus) et leur nombre au milieu.
- Sauvegarde dépassée (30 s de construction possible sans elle) : orange et voile pâles, bords pointillés. Sans texte.

**Boutique, aide au choix** (nourriture, vêtements, intérieurs, tant que le jeu montre la boutique ; `src/shop_choice.*`, `src/shop_page_choice.cpp`).
| | Cartes des habitants | Article touché | Habitant touché |
|---|---|---|---|
| Nourriture | estomac, plats aimés déjà donnés ; l'estomac le plus vide d'abord | cœur aimé, coche déjà donné, « ? » jamais donné, croix détesté | mêmes signes sur le comptoir |
| Vêtements | tenue entière, ou haut, bas, chapeau, chaussures | ce que chacun porte à cet endroit, coche s'il a l'article | comptoir = sa garde-robe |
| Intérieurs | image de la chambre ; chambre d'origine : façade de la maison, si elle n'est pas partagée ; maison partagée : visage seul | coche sur les chambres de ce style | son style en tête |

- Comptoir : offres d'abord, un écart, puis articles découverts ; pas de stock, que le haut affiche déjà. Bulle : le nom seul, qui ouvre la fiche ;
  elle se cache si l'article sort de l'écran.
- Taille des cartes selon le nombre : 1-3, 4-6, 7-15, 16-70 (cette dernière défile, et un article touché remet en tête ceux qu'il concerne). À 7-15 : deux plats aimés, deux
  vêtements ; à plus de 15 : l'estomac ou une pièce. Comptoir : 240 articles au plus, les catégories montrent le reste.
- Sortie de la boutique : offres, bulle et choix partent aussitôt, la liste revient après 2 s.

**Boutique, liste.** Plus ouverte seule par le jeu : la boutique d'extérieur mène à `batir`, trésors et créations laissent l'onglet. Colonne « dans la boutique » : page gardée ou ouverte à la main.
| Boutique | Dans la boutique | Ouverte à la main ailleurs |
|---|---|---|
| Nourriture | affiche des quatre plats du jour, puis plats découverts | plats découverts |
| Vêtements | offre du jour (tenues et pièces), puis vêtements découverts | vêtements découverts |
| Intérieurs | catalogue du style de la semaine, puis styles découverts | styles découverts |
| Extérieur | objets découverts, bouton vers la construction | identique |
| Trésors | trésors possédés, prix de rachat | trésors possédés, sans prix de rachat |
| Créations | phrase du jeu si rien n'a été créé, sinon papier seul | identique |

Le marché est exclu (D26). La page ne montre ni le porte-monnaie ni un article « verrouillé ». Un nom ou une image que le jeu ne donne pas reste vide.

Choix à nous :
- Bouton « tout » en tête des catégories (quadrillage des outils du jeu) ; les boutiques du jeu n'en ont pas.
- Offres réduites à 0,82 pour que les premiers articles paraissent dessous ; vêtements dessinés sans leur marge vide.
- La grille (3, 4 ou 5 colonnes), les marges et la répartition sur 1240 x 1080.
- Les vagues en haut et en bas : textures et couleurs du jeu, hauteur à nous.
- Appuyer de nouveau sur une catégorie choisie rend la liste entière.
- Une seule case par vêtement ou objet à plusieurs coloris ; son nombre est la somme des coloris.
- Les coloris du style de la semaine sont montrés par leurs images ; le jeu met des pastilles.
- Si le papier n'est pas prêt après 4 s, la liste entre quand même.

**Atelier.**
- **Galerie** : une vignette par création, la plus récente d'abord, un onglet par sorte présente dans la
  sauvegarde et un onglet pour toutes. Une sorte sans création n'a pas d'onglet.
- **Fiche** : la vignette, le nom, les habitants qui la portent ou la possèdent, les jumelles si elle est
  posée sur l'île (chaque appui mène à l'endroit suivant), le pinceau si son dessin est lisible.
- **Modèle** : le dessin de 256 x 256 à 3 px par pixel (768, la taille de la toile du jeu), les trois
  quadrillages du jeu, jusqu'à neuf couleurs avec leur place dans le nuancier du jeu, le guide de pliage.
- **Carte** : les sols créés sont dessinés à la place des hachures, les blocs créés portent leur dessin.
- **Vide** : une image et « Aucune création pour l'instant. » La palette de l'atelier n'y paraît que si
  `Unlock.EnterAtelierCount` > 0 ; sinon, le pinceau estompé de la page Objets.

**Objets.** La carte d'article montre le prix dans une pastille sous l'image, et deux tris s'ajoutent : prix décroissant et
croissant (textes `Sort_PriceHighToLow` et `Sort_PriceLowToHigh` du jeu). Les tris par prix n'existent que sur un
rayon dont des prix sont connus. Les tenues n'ont pas de prix : la table n'en donne pas.

## Ce qui change en 0.7.0 (pas encore vu sur le Thor ; l'emporte sur les sections 0.6.0)
- **Île** : carte rapide, puis carte en modèles. Un toucher à côté d'un bâtiment ou d'une maison l'ouvre, jusqu'à 12 px d'écran et une case au
  plus (1 case au zoom 1, 0,6 au zoom 2, 0,4 au zoom 3) ; un toucher sur un toit ou une couronne d'arbre aussi. Distances : à nous.
- **Fiches de lieu et d'objet** : voile noir (opacité 200 sur 255, `Menu_ItemBookInfo_00`) jusqu'à y 948 ; les onglets restent clairs et actifs.
  Objet : cadre fixe et contenu qui glisse ; flèches seulement s'il existe un voisin ; description sur 4 lignes au plus. Catégories : huit
  images `shelf{i}`.
- **Montrer sur la carte** : la vignette du logement `[905, 634, 303, 156]` (`home.tap`) et les jumelles `card.locate` `[1018, 616, 108, 116]`
  ouvrent l'Île au zoom 3, centrée sur la maison ou l'objet (au bord de l'île, au plus près). Les jumelles ne sont là que si l'objet est
  posé sur l'île. Pas de logement : pas de vignette, pas de zone de toucher.
- **Relations** : toucher quelqu'un : anneau orange dès le tick suivant, puis fiche de la paire `[336, 696, 852, 160]` (16 px de plus au-dessus pour le nuage d'un amour secret). Un autre visage : la
  fiche change, la toile ne bouge pas. Le même visage encore, ou la fiche : cette personne passe au milieu. Le champ ou le visage du milieu
  ferment la fiche ; sans fiche, le milieu ouvre la fiche d'habitant. Un toucher à 32 px au plus d'un visage le vise, jamais celui du milieu.
  Jusqu'à 25 liens rien n'est caché ; sans fiche, la toile est 88 px plus bas, au centre du champ. Au-delà, la fiche recouvre des visages.
  Fiche de paire (D44) : papier à la couleur du lien, « Amis » en haut, une flèche par sens avec son ressenti, « Dispute » à côté du titre, bouton de
  rencontre à droite. Amour secret : flèche rose, nuage du jeu sur celui qui aime. Toile : ressenti sous chaque nom, trait rose avec une pointe vers la
  personne aimée, nuage jusqu'à 8 liens ; au-delà, « Amour secret » dans la légende.
- **Fiche d'habitant, relations** : qui aime en secret a la ligne rose de l'autre, « Amour secret » et son espoir ; chez l'autre, l'étiquette seule.
- **Noms** : majuscule en tête pour les objets, aliments, vêtements et bâtiments.

## Mise en page en 0.6.0 (D16)
- **Quatre onglets** : Île, Habitants, Relations, Objets. Une seule taille de lettres, celle du mot le plus long ; fond peint seulement sous l'onglet choisi. Images `[51 + 310k, 954, 208, 120]`, zones de toucher `[310k, 948, 310, 132]`
  (toute la largeur, sans trou). La page Plus est retirée ; l'anti-spoiler est permanent, sans réglage.
- **Île** : un cadre blanc `[12, 8, 1216, 920]` ; dedans, le titre `tlc.title` `[20, 16, 1200, 72]` (texte du jeu
  `Menu_IslandInfo_00/IslandName`, « Île <nom> », argent aligné à droite ; nom inconnu : l'argent seul) et la carte `terrain`
  `[20, 102, 1200, 800]`, zoom 1 à 3. Plus de liste, d'en-tête ni de légende. Toucher une maison ouvre toujours sa fiche.
- **Fiche d'un bâtiment (E)** : toucher hors des maisons un objet posé (cases de son emprise, `src/places.*`) pose la fiche
  `map.card` `[40, 200, 1160, 560]` sous un voile `#C8FFFFFF` qui la ferme (`place_close`). Icône, nom et description
  `MapObject*_Caption` du jeu ; ni quantité ni prix. Même mise en page que la fiche d'objet, et même fondu que la fiche
  d'habitant (`ProfIn`, 10 images, `map.card_fade`), une fois l'image arrivée (`map.has_card`). Une autre page ou une nouvelle
  sauvegarde la ferme. Le jeu n'a pas de telle fiche : mise en page à nous. Les mauvaises herbes, que la carte ne dessine pas,
  ne s'ouvrent pas ; un objet que les tables du jeu ne connaissent pas non plus.
- **Habitants et Relations** : rangées de 276 × 80 en (16, 132), tous les 88 px ; zone de toucher `[8, 132, 292, 88]`, toute la
  colonne jusqu'à x 300. Relations : plus de titre ni de phrase d'aide sur la carte ; le champ va de y 24 à 856 dans l'image,
  la fiche de paire en y 564 (ou −532 quand le voisin est en bas).
- **Mentions retirées** : « D'après la dernière sauvegarde » (carte, Relations, Objets), « Couleur du sol indisponible » et la
  légende, la page Plus. La mention « non officiel » reste dans le README.
- Tailles, marges et corps de texte du titre et des rangées : choix à nous, à vérifier à l'œil sur le Thor.

## Fiche : nom d'une pièce de tenue au toucher (B2)
- Zone `piece.tap` `[897, 454, 319, 124]` sur la carte de la tenue (`sheet_piece`, `$tap`). Le module retrouve la pièce par
  `OutfitPieceAt` (même disposition que le dessin, `OutfitIconRect`), avec une marge d'une demi-gouttière (5 px, choix à nous).
- Bulle `piece` `[897, 378, 319, 76]` juste au-dessus de la carte : `sel.piece` (clé d'une image dessinée sur le fil des images),
  `sel.has_piece`. Une autre pièce montre son nom ; la même pièce, ou la carte à côté des icônes, ferme la bulle. Elle part aussi
  avec un autre habitant, une sauvegarde sans cette pièce et la fermeture de la fiche (dès le bouton Carte).
- **Lecture seule** : le toucher ne change que ce qui est publié. Aucune action vers le jeu ni la sauvegarde ; la tenue ne
  change jamais.

## Objets en 0.6.0 : fiche d'objet et tri (D2)
- **Toucher une tuile** (`item_open`, indice dans l'ordre affiché) : voile blanc `#C8FFFFFF` tout de suite, puis la fiche
  `inv.card` `[40, 200, 1160, 560]` (`ItemCard`, d'après `Menu_ItemBookInfo_00` : icône, nom, quantité, description) en
  fondu `inv.card_fade` 0 à 10 dès que son image est arrivée (comme la fiche de paire des Relations).
- **Flèches** `[0, 400, 110, 140]` et `[1130, 400, 110, 140]` (`item_step` −1 / +1) : flèche `ArrowPage^s` de
  `Common_ArrowPage_00`, couleur de son matériau (219, 180, 75), à l'échelle (1 ; 1,1) ; la gauche est son miroir. Pas de flèche
  au bout de la liste (pas de bouclage, choix à nous). Sa boucle `N_Loop_00` n'est pas jouée. La fiche voisine est préchargée
  (`inv.card_next`).
- **Fermeture** : toucher le voile (`item_close`), changer de tri, de catégorie ou de page.
- **Tri** : bouton `inv.sort` `[836, 136, 360, 56]` en haut à droite du papier (`items_sort`). Il passe par l'ordre de la
  sauvegarde, puis `Sort_Dictionary`, `Sort_StockNumDec`, `Sort_Arrival`, `Sort_RecentObtained` (mots de
  `Common_Footer_00`), puis revient au début. L'ordre de la sauvegarde, que le jeu ne nomme pas, porte le mot de pied de page
  `ResidentList_ManualSort`. Place, taille et pastille (coins `CharacterBg`, blanc sur le papier) : choix à nous ; le jeu montre
  ses tris dans le pied de page. Pas de tri par prix (prix non affichés).
- Pas encore : idées de cadeaux sur la fiche (aucun goût découvert sur la vraie sauvegarde) ; le défilement ne revient pas en
  haut quand le tri change (`reset_bind` suit seulement `inv.shelf`).

## Depuis la 0.13.1
- Pas de cadenas. Quatre onglets centrés, tous les 270 px (centres 215, 485, 755, 1025). Page `mii` : pas de retour.
- Carte : vue à 45°, bords blancs de 12 px à gauche et à droite, coins de 40 px (à nous), ouverte à 2,3 fois.

## Depuis la 0.13.2
- Page `mii` : rangée des réglages `[90, 148, 1060, 84]` sous les parties, les personnalités à partir de `y` 244 (680 de haut). Orange : réglage bougé. Sans réglage pour la partie, pas de rangée.
- Carte : traits du jeu au-dessus de la tête, taille d'une bulle, sans montée.
