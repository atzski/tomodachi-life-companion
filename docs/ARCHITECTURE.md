# Architecture

```
sauvegarde du jeu ──(service lecture seule d'Eden Duo)──► thread du module
                                                            │ conteneur .sav → Island
mémoire du jeu (plus tard, mêmes clés) ─────────────────►   │
                                                            ▼
                                              Snapshot immuable (shared_ptr)
                                   ┌────────────────────────┴───────────────┐
                         sample(), 60 Hz                         load_image(), thread d'images
                         publie les valeurs                       dessine carte, textures, portraits
                                   └───────────► manifest.json ◄────────────┘
                                            pages, widgets, gestes
```

## Couches
| Couche | Rôle | État |
|---|---|---|
| Conteneur (`save_container`) | Octets → champs typés, bornes vérifiées | Fait |
| Modèle (`island`) | Champs → habitants, plats, tenue, date, historique, terrain, objets posés, inventaire brut | Fait (0.5.0) |
| Fournisseur | Sauvegarde aujourd'hui, mémoire plus tard, même modèle | Sauvegarde faite |
| Politique | Anti-spoiler, disponibilité, fraîcheur | Anti-spoiler dans `profile`, `inventory`, `relations` |
| Ressources (`zstd_decode`, `game_files`, `byml`, `catalog`) | RomFS → polices, textures (BC1/4/5, ASTC), textes, tables RSDB | Fait |
| Portraits (`portraits`) | Copie de l'image du jeu → portraits et noms ; fichiers privés | Fait |
| Écrans (`island_map`, `profile`, `inventory`, `relations`) | Carte, faits de la fiche, objets en stock, disposition des relations | Fait (0.5.0) |
| Présentation (`game_art`) | Dessin des images avec les masques et la police du jeu | Fait |
| Hôte (`module.cpp`) | ABI Eden Duo, threads, publication | Fait |

Tout sauf `module.cpp` ignore Eden et se teste sur PC.

## Fichiers `src/`
| Fichier | Rôle |
|---|---|
| `byml.*` | Vue en lecture seule d'un BYML v2–7, petit ou gros-boutiste ; profondeur bornée. Ne pas déplacer un `Byml` dont les nœuds servent |
| `catalog.*` | `Catalog::Load` : RSDB + `Mals/<langue>` → noms, icônes, prix, emprises par rayon. ~590 ms sur PC (Debug + ASan), 29 ms en Release |
| `bfres.*` | Modèles `Model/*.bfres.zs`, lectures bornées |
| `raster.*` | Triangles → pixels, vue parallèle du sud, carte d'ombre, numéro de l'objet vu |
| `map_scene.*` | `ModelStore` (modèles et matériaux), `RenderGround` (l'île entière). Lent : seulement sur `map_worker_` |
| `motion.h`, `transitions.h` | Courbes du jeu échantillonnées par le compilateur, numéro d'image (`FramesOf`), `Card` (fermée, entre, ouverte, sort) |
| `page_wave.*` | La vague qui change la page : `PageWave` (où elle en est, pur), `Art` (bords et motifs tirés des masques du jeu), `Looks` (couleurs) |
| `island_map.*` | `MapArt`, la carte rapide : couleurs des sols mesurées sur les icônes, objets, maisons et bulles ; image 2400 × 1600 (20 px par case, 15,36 Mo) |
| `places.*` | `WhatIsAt` : au toucher de la carte, la maison d'abord (`ResidentAt`), sinon l'objet posé dont l'emprise tournée (`TurnedFootprint`) contient la case, sinon ce que la carte en modèles y montre (`MapGround::ObjectSeen` : un toit), sinon le plus proche à 12 px d'écran et une case au plus ; `PlaceOf` : nom, description et icône de sa fiche ; `CopiesOf` et `ViewOf` : montrer sur la carte. Un passage sur les objets posés, sans attente : le toucher ne prend le catalogue que par `try_lock` |
| `profile.*` | `ShownName` : seul endroit qui prépare un nom du jeu (majuscule, `nullopt` si un mot manque) ; `FactsOf` : plats (règle anti-spoiler unique), estomac, tenue, âge ; `IconPicture` |
| `inventory.*` | `Owned` : objets en stock (`OwnNum > 0`) par catégorie, nommés par le catalogue |
| `relations.*` | `LayOutRelations` : disposition partagée entre le dessin et le toucher ; `ShownBonds`, `TieTo` |

## Threads
| Thread | Autorisé | Interdit |
|---|---|---|
| Tick (`sample`, `tick`) | Copier un pointeur, publier, prendre l'image copiée par l'hôte | Fichiers, décodage, rendu, attente |
| Module (`worker_`, priorité basse) | Lire et décoder la sauvegarde, découper et garder les portraits, calculer les clés d'image (empreintes) | Publier |
| Carte (`map_worker_`, priorité basse) | Lire les modèles, dessiner l'île ; un travail à la fois, le dernier demandé gagne | Publier ; attendre le tick |
| Images d'Eden (`load_image`) | Décoder et dessiner | Publier ; toucher un état non protégé |

Exception assumée : le premier appel au service de sauvegarde a lieu sur le tick, car l'hôte y ouvre le dossier.

Sur le fil des images (0.5.0) : catalogue chargé une fois par `CatalogFor` (mutex propre, essais limités), partagé par la carte,
la fiche et les objets ; carte (`MapLook`, `DrawMap`, rechargée seulement si sols ou objets changent) ; icônes ASTC par `decode_astc`
de l'hôte, en cache borné (1024 entrées et 24 Mo, le moins récent part ; choix à nous) ; inventaire (`StockFor`, une fois par sauvegarde) ; graphes et fiches de paire des relations.
Le tick ne fait que publier ; la disposition des relations est calculée avec les clés (`NameKeys`).

## Carte en modèles (D19)
- `map_worker_` part quand la carte rapide est livrée : l'ouverture ne change pas. Il garde une copie de l'hôte de `LoadImage` et n'appelle
  que la lecture de la RomFS, le journal et le décodeur ASTC. Il s'arrête entre deux bandes ou deux modèles ; le destructeur l'attend.
- `Snapshot::ground` (sols, objets et rotation, maisons, personnalités) décide seul d'un nouveau dessin ; un visage ou l'argent, non.
- Clé publiée : `terrain`, puis `terrain#m<n>`. Ce qui suit `#` ne sert pas à retrouver ce qu'il faut dessiner, mais fait une image nouvelle
  pour l'hôte. Les vignettes des fiches portent le même suffixe et sont découpées dans la même image.
- Sol changé par une sauvegarde : l'ancienne carte reste jusqu'à la nouvelle. Modèle illisible : icône de l'objet. Côtes ou sols
  illisibles : carte rapide, sans nouvel essai pour ce sol.

## Mouvement
- `tick_at_` est l'heure du tick ; tout mouvement part d'un tick (`StartAt`). Qui publie un mouvement appelle `Moving()` à chaque tick ;
  `PublishBeat`, en dernier, en déduit `ui.beat` (60 images/s) et l'arrêt de la vague.
- `PublishAlpha` : opacité propre × celle du contenu, de 0 à 255. `FX_CARDS` (`tools/build.py`) liste ces valeurs (D20).
- Une fiche a deux valeurs : `*.has_card` (dessinée) et `*.card_live` (répond au toucher). Elle sort encore dessinée, mais ne répond plus.
- `src_fade_ms` et `src_fade_bind` sont interdits ([KNOWN_ISSUES](KNOWN_ISSUES.md)).
- Relations : `focus_` et `pair_` sont demandés ; `web_`, `card_` et `recentre_` sont montrés et suivent dans `PublishRelations`.

## Montrer sur la carte (D21)
`locate_home` et `locate_item` gardent une vue (`home_next_`) et tournent la page. `PublishHome` ne publie la nouvelle vue (`map.zoom`,
`map.cx`, `map.cy`) et n'augmente `map.reset` (`view_reset_bind`) que sur la page Île : l'hôte n'applique les vues que sur la page
affichée. Cette vue reste ensuite la vue de départ : l'hôte suit une vue de départ qui change quand le joueur n'a pas bougé la carte.

## Pages du manifeste
Quatre pages (D16) : `ile` (départ, titre et carte), `habitants` (liste et fiche), `relations`, `objets`. Fond, barre d'onglets
et messages sont recopiés sur chaque page, l'en-tête sur les trois dernières. Le module ne déclenche pas d'action de page : les onglets sont ses actions (`tab`) ; il efface
le contenu (la vague, D35 ; sans ses images, `ui.fx` et le `ListSwitch` du jeu), puis publie `nav.tab`, que quatre `page_binds` suivent sans transition de l'hôte (D17 ;
source : `mod_pages.cpp` d'Eden Duo ; pas encore vu sur le Thor). Il lit la page affichée par `get_text("__page")` ; les valeurs des pages Objets et Relations, et la ligne surlignée
des Habitants, ne sont publiées que sur leur page. `tools/build.py` (`check_pages`) refuse tout widget
sous y = 948, hors fond et onglets.

## La vague entre deux pages (D35)
- `FollowWave` (tick) décide : fermer tant qu'une page est voulue (`tab_switch_->wave`, ou `ContextNav::Wanted`), ouvrir quand la page présente a ses images (`PageHas`, `kit_in_`, aucune image dessinée depuis 3 ticks).
  `ContextNav::Step` ne demande la page que si `covered` ; la main passe par `TurnBehindWave`.
- Les widgets sont les mêmes sur chaque page, ajoutés par `tools/build.py` (`inject_wave`) : `wave.a*` sous la barre d'onglets, `wave.b*` sur tout. Valeurs globales : la page qui arrive est dessinée fermée dès sa première image.
- Images : 48 bords de 620 px, demi-taille, blancs, teintés par `wave.tint` (couleur × 8 + opacité) ; 9,2 Mo. Un blanc de 2 × 2 px étiré fait les rideaux ; un motif par lieu, 1,3 Mo, demandé la première fois. Clés fixes
  `module:tlc:swell:…`, gardées en usage sur chaque page ; demandées après la première carte. Rien n'est envoyé pendant une vague, sauf un motif jamais vu. Le tick ne fait que lire des tables.

## Une page dans ses propres fichiers (0.8.0)
Les pages sans onglet (`batir`, `boutique`, `atelier`, `news`, `journal`, `dessin`, `mii`, `logo`) sont des `tlc::ContextPage` (`src/page_kit.h`), chacune dans sa paire de fichiers. `module.cpp` ne connaît que leur nom : clés `module:tlc:<mot>:…`, actions `<mot>_…`, valeurs `<mot>.…`. Trois fils les appellent : le tick (`Publish`, `Act`), l'ouvrier des images (`Draw`), celui de la sauvegarde (`Save`, `Work`). Les outils de dessin sont dans `src/canvas.h`.

Opacité : chaque page a la sienne, `fx.<page>`. Elle vaut 0 tant que l'hôte n'a pas dit que la page est affichée, sinon une page tournée par le jeu apparaîtrait une image durant, pleine, avant son entrée.

**Entrée d'une page.** `Loaded()` dit si les images avec lesquelles la page s'ouvre sont là. Jusque-là, `OpenWait()` au plus (900 ms, 12 s pour `batir` : les tables du jeu puis la première carte,
à nous), seul le fond paraît : sans cela, cartes et outils apparaissaient un par un (`AwaitKit`). Page ouverte avant les ressources du jeu : l'attente recommence quand elles arrivent. La boutique attend de même son papier et
ses deux premières rangées ; d'une boutique à l'autre, l'ancien papier reste dessous jusqu'à ce que le nouveau le couvre (`shop.has_under`). L'icône de retour est chargée d'avance.

**Avant de tourner (0.9.0).** `KitsAhead` désigne la page vers laquelle on va ; elle publie avec `PageTick::coming`, et `Opening()` donne les clés avec lesquelles elle s'ouvre. Les quatre onglets et `boutique` les demandent
par quarante images cachées de 2 × 2 (`kit.a<i>`). La page tourne quand `KitReady` les voit là, ou après 350 ms (à la main) ou 1 s (par le jeu), durées à nous. Une page tournée garde les clés demandées, même si le numéro d'envoi a changé entre-temps.
Boutique : le papier et le nom entrent dès qu'ils sont là, sans attendre la liste.

**Une seule file, un seul cache.** Les douze pages partagent la file de l'hôte et ses 64 Mio. Mesuré par `test_tour.inc` : 10 à 25 Mio par
page, 31 au plus dans les vêtements sans compter le découpage du défilement. `Tag()` change tous les 32 Mio envoyés : ce qui est à l'écran est alors redemandé, l'ancienne image restant
affichée. Une image sans étiquette peut avoir été oubliée par l'hôte sans que le module le sache.

## Suivre le jeu (0.8.0)
**Après plus de 0,5 s sans tick** (second écran caché), rien de ce qui a été vu ne vaut plus : une boutique n'est de nouveau « ouverte » qu'après une
nouvelle image qui la montre. La page, elle, reste.

1. `Look` demande une copie de l'image du jeu toutes les 0,6 s (2 s au plus lent : 5 échecs de suite). La même copie sert aux portraits ; si leur ouvrier est occupé, il la manque, rien n'attend.
2. `ScreenOf` (`src/screen_context.*`, pur) lit quelques centaines de pixels et nomme l'écran.
3. `ContextNav` (`src/context_nav.h`, pur) décide de la page. « Inconnu » ne veut jamais dire « fini ».

| Règle | Valeur (à nous) |
|---|---|
| Entrer dans le mode construction | 2 images différentes, 150 ms |
| Entrer dans une boutique | 1 image (papier et porte-monnaie) |
| Sortir | île, menu X ou liste vus 2 fois, 600 ms |
| Boutique d'extérieur | page `batir`, mêmes règles qu'une boutique |
| Trésors, créations, ou rien à dire des habitants (`ShopPage::Helps`) | contexte suivi, sans page (`NoPage`) : l'onglet reste |
| News | 1 image ; du studio aux reportages, un seul contexte, gardé 30 s |
| Boutique non reconnue | gardée 30 s ; construction : sans limite |
| Après un geste du joueur | 1,5 s sans tourner |
| Onglet choisi pendant un contexte | gagne jusqu'à la fin de ce contexte |

L'hôte ne tourne une page que sur un changement de `nav.tab`, et le garde en attente sous un doigt : la demande ne dure donc qu'un tick, puis elle est retirée. Piège : la première valeur publiée arme les `page_binds` sans rien tourner. Le module publie d'abord le numéro du logo, puis celui de l'île.

Cadenas : retiré en 0.13.1 (D46).

## Le bas commande le haut (0.10.0, D37)
`src/pad_driver.*` tient une suite d'étapes : appuyer, regarder, vérifier. Un seul propriétaire à la fois (`GoTo`, `Build`, `Gesture`, `Shop`, `Brush`).
- **Chemin d'une touche.** Le module publie `pad.on` et une `pad.<touche>` à chaque tick où elle est enfoncée ; la règle `enforce` du manifeste relance l'action `button` au même tick, tenue 2 ticks.
  `enforce_gate` ferme toutes les règles le reste du temps : sans elle, l'hôte écrirait une ligne de journal par règle et par tick. Une touche enfoncée en écrit encore 15 par tick.
- **Images.** Deux copies par seconde au plus : le pilote passe au rythme le plus rapide. Un regard ne croit qu'une copie demandée après la dernière touche.
- **Aller à un habitant** (`src/mii_list.*`, `GoBlock`) : Y, lire le nom sous le curseur, gauche ou droite (ZL, ZR au-delà d'une page), relire, A. Le nom est découpé par le tick et lu sur un fil à part.
- **Départ** : l'île, une maison, ou la liste déjà ouverte. Ailleurs rien n'est enfoncé. Habitant introuvable : la liste ouverte par nous est refermée par B.
- **Autres gestes** (`src/island_gestures.*`) : bulle suivante, rencontre, cadeaux, lignes du menu. `Sight` reconnaît les écrans qu'eux seuls attendent. **Boutiques** (`src/shop_gestures.*`) : lire la bulle du curseur, croix, relire. `src/brush_gestures.*` est éteint.
- **Page quittée** : `GoBlock::Page` arrête ce qui ne sert que la construction ou la boutique.
- **Journal** : `TLC list column <0-5> slot <n> chosen <0|1>` à chaque lecture, `TLC pad go <fin> arrived=<0|1> looks=<n> after <ms> ms`. Aucun nom.
- Une page à part reçoit le pilote par `PageTick::Pad()` et chaque copie par `ContextPage::Look`.

## La page « batir »
| Fichier | Rôle | Fil |
|---|---|---|
| `src/build_data.*` | emprises, catégories, limites de l'île, lues dans les tables du jeu | ouvrier des images |
| `src/build_sight.*` | ce que l'éditeur du jeu montre et permet, lu dans la copie de son image | tick |
| `src/build_names.*` | quel objet du tiroir est ce nom | ouvrier des images |
| `src/build_hand.*` | les touches d'une carte d'en bas à la même chose en main dans le jeu. Logique pure | tick |
| `src/build_draw.*` | images du stock, du pavé, des touches | ouvrier des images |
| `src/build_page.cpp` | doigts, actions, valeurs publiées | tick |
| `src/build_page_work.cpp` | sauvegarde, stock, clés d'images | sauvegarde, images |

**`PageDraw::Island()`, `PageTick::island`.** L'île vue de dessus, sans bulles : celle des modèles 3D si elle est prête, sinon la carte rapide.

## Le logo et les appuis
- Clés `module:tlc:logo:0` à `28` : ballon, 13 côtés blancs, 13 lettres, mot, signe. Places : `logo::RestOf`, répétées dans le manifeste et
  comparées par `test_logo.inc`.
- File d'images : `logo.more` (les 29 images sont là) ouvre le reste (onglets, cadre, carte, en 2 × 2 px) ; `logo.next` ouvre la vague, au
  plus tard à 1,5 s.
- Le logo reste tant que l'image du jeu n'a pas montré un écran de jeu (`IsPlay`, `screen_context.h`) ; une fois suffit. L'écran-titre est l'île sans ses
  boutons, derrière le ballon du logo : jamais reconnu comme l'île. Un toucher le quitte. Sans copie d'image pendant 30 s (`logo::Blind`, à nous), il part seul.
- `Companion::HomeLoaded` dit au logo que la carte est là ou ne viendra pas.
- `Companion::Pressed`, `PressOf`, `PublishPresses`, `PublishCardButton` : un seul appui à la fois. Un bouton posé sur une fiche multiplie les deux
  échelles et garde son milieu par `_dx`, `_dy`.

## Lecture sans valeur corrompue
Le jeu peut écrire pendant la lecture. Un état n'est accepté qu'après **deux lectures identiques** des trois fichiers
et un décodage réussi. Sinon la dernière version saine reste affichée. Lecture toutes les 5 s.

## Portraits
Copie demandée toutes les 0,6 s (0.8.0, commune avec le suivi du jeu). Quatre pixels suffisent à écarter les autres écrans.
Un portrait compte s'il est identique sur deux copies de suite (dès la première pour un habitant qui n'en a aucun) : la liste glisse, la main bouge, une copie peut tomber en plein dessin.
Un nom est lu une fois par place et par sauvegarde. Un habitant désigné par deux places n'est pris nulle part. Le ménage des fichiers
épargne l'île en cours.
Le portrait choisi, caché par la main, est ignoré. L'hôte doit être en Vulkan avec GPU asynchrone, le jeu en 1920 × 1080.

## Images
La clé contient un numéro de génération (`module:tlc:terrain:3`) : nouvelle donnée, nouvelle clé, pas de cache périmé.
Chaque image livrée repeint toute la page : pré-rendre les animations, puis alterner les vues déjà chargées.

## Contraintes d'Eden Duo
- Runtime 25, ABI de module 1. Canevas 1240×1080.
- Rendu CPU, environ 30 Hz hors animation ; repeinture partielle sous 60 % de la surface et 4 zones.
- Neuf widgets : `rect`, `label`, `value`, `bar`, `button`, `pips`, `image`, `map`, `chart`.
- Courbes : `linear`, `ease_in`, `ease_out`, `ease_in_out` uniquement.
- Images : 4096×4096, 16 Mio chacune, 128 en attente, cache de 64 Mio.
- Dans l'archive, le module est sous `dualscreen/modules/`, alors que le manifeste écrit `modules/`.

## Images du module : règles de l'hôte
Relevées dans `mod_module_services.cpp` et `mod_ui.cpp` d'Eden Duo (runtime 25).
- Une image n'est demandée que si son widget est visible. Une teinte transparente compte comme visible : c'est notre préchargement.
- Une image en attente laisse voir la précédente du même widget, sauf `src_hold: false`.
- Le cache fait 64 Mo et oublie sans prévenir. Les clés de fiche portent donc une époque (`#n`), changée tous les 32 Mo envoyés
  (habitant, lieu, objet, paire), prise au toucher (`EpochTag`).
- L'hôte ne regarde ce que publie `sample` qu'un tick sur deux, moins si son fil de dessin est en retard, et une image ne compte comme utilisée
  que dessinée. Une demande d'avance reste donc publiée jusqu'à preuve de l'envoi. Pour les habitants de la carte (`living::Walk::Ahead`) : au retour
  de la page ils restent debout jusqu'à ce que toutes leurs images soient là (une image d'un pixel au nom neuf, demandée derrière, le prouve : la file
  est dans l'ordre), puis toutes sont redemandées à tour de rôle, 79 par quart de seconde, pour que l'hôte ne les oublie pas. Pendant qu'une page ou une
  image arrive (`crowded`), toutes à la fois, 255 au plus : ce qui entre chasse ce qui n'a pas été dessiné depuis le plus longtemps. Sans cela ils clignotaient (0.9.1) : hôte
  reproduit sur le PC, 13 minutes, 76 trous avant, 0 après ; pages changées très vite, 73 trous sans `crowded`, 0 avec. Pas encore vu sur le Thor.
- Sans `tint`, une image est multipliée par `#E6ECF2` : toujours déclarer `#FFFFFFFF`.
- Cinq échecs sur une clé : elle n'est plus jamais demandée.

File d'attente (eden-duo `959aebb`, `mod_module_services.cpp`) :
- Une seule file, premier arrivé premier servi (`push_back` l. 575, `pop_front` l. 385-386), et un seul fil qui appelle `load_image` (l. 374-392).
- Rien n'est retiré de la file quand le widget disparaît ou change de clé : une demande périmée passe quand même avant la suivante. Seul un changement de police vide les résultats (l. 417-420).
- Une clé n'est en file qu'une fois (`pending`, l. 572-573), 128 au plus.
- Un échec (pas d'appel au `sink`) est muet : la clé n'est redemandée qu'à un redessin, après 2 s × essais, et jamais après 5 échecs (l. 428-434, 564-571).
- Donc ne jamais refuser une clé pour « annuler » une demande périmée : elle mourrait après 5 refus.

Ce que le module en tire (0.6.0) :
- `LoadImage` sert aussi les clés du snapshot précédent (`previous_`) : une clé est l'empreinte de ce qu'elle montre, l'image reste juste.
- Relations (0.7.0) : préchargements `rel.g{i}` (80 au plus) : la toile demandée, la fiche et les visages de la personne touchée, puis 17 visages, 6 fiches et 4 toiles. Trois visages ou une grande image en attente à la fois (choix à nous).
- Une clé de carte du snapshot précédent est dessinée avec les ressources déjà chargées (`MapLook`, `stale`), sans recharger. Un échec de `MapArt::Load` est réessayé 5 fois au plus, 2 s d'écart ; une réussite efface « CARTE INDISPONIBLE ».
- Portraits nouveaux : un snapshot au plus toutes les 4 s (`FacesEvery`, choix à nous), car chaque visage change la clé de la carte (15 Mo).
- Clés des fiches : `#<époque>.<essais du catalogue>` ; l'arrivée du catalogue redessine la fiche, les goûts et la pièce de tenue.
- Touchers : pendant un recentrage, le dernier `rel_tap` est gardé puis lu sur la nouvelle toile ; `map_tap` est refusé tant que la carte de la sauvegarde courante ne l'est pas (l'ancienne image reste affichée pendant le dessin).
- Objets : le stock précédent reste publié jusqu'au nouveau ; la fiche ouverte retrouve son objet par sa clé, et ne se ferme que s'il a disparu ou changé.
- `delivered_` garde l'octet d'envoi de chaque image ; une entrée est oubliée après 256 Mo envoyés (choix à nous), sauf clés fixes et clés du snapshot courant. `fx.beat` attend `ui.opened` ; les rangées préchargées de la page Île attendent `ui.ready` (moins de 128 demandes à l'ouverture ; ce que fait l'hôte au-delà n'est pas relevé).
- Relations : cadre et champ fixes (`relfield`), toile sur fond transparent (`graph`), visage seul (`relface`), légende (`relkey`), fiche (`pair`).
- Journal : `TLC image <genre> <8 derniers chiffres> drawn <n> ms asked= current= ok=` pour chaque graphe, chaque image de plus de 300 ms et chaque clé du snapshot précédent ; `TLC snapshot revision <n>` à chaque nouveau snapshot ; `TLC memory` chaque minute : octets gardés par la carte en modèles, la carte rapide, le catalogue, les masques et polices, les icônes et les portraits.

## La page « news » (0.9.0)
`src/news_page.*`, page 7 de `nav::Page` (le logo devient 8). 193 images demandées par seize emplacements invisibles (`news.want0` à `15`), la file de l'hôte en acceptant 128 pour tout le monde :

| Images | Nombre | Taille | Octets |
|---|---|---|---|
| Globe | 180 | 172 × 172, dessinées en cases de 3 px | 21,3 Mo |
| Décor | 1 | 1240 × 1080 | 5,4 Mo |
| Transition, lettres, lumière, lignes, anneaux | 12 | | 5,5 Mo |
| Total | 193 | | 32,2 Mo (30,7 Mio) |

Le globe est posé deux fois, la seconde un pixel plus bas et à moitié (`news.soft`) : l'hôte agrandit sans lissage, et ses cases de 3 px ont ainsi des bords doux. La vague du fond n'est plus dessinée sous le studio (`news.wave`). Ce qui reste des dessins est rendu 3 s après la sortie.

Sur le PC, optimisé : 0,9 ms par image du globe (la première 56 à 76 ms, lecture de la texture), 0,4 s pour tout le décor d'un coup. Pas mesuré sur le Thor. Le total reste sous une époque du cache (32 Mio) : rien n'est redemandé pendant une visite. La clé (`Tag`) est prise à la demande d'avance, sinon à l'entrée, et gardée jusqu'à la sortie.

**Avant de tourner.** La page demande ses 13 images fixes depuis la page d'avant (`PageTick::coming`), les quatre pans de la transition d'abord : eux seuls sont attendus, ils cachent le chargement du reste. Le globe n'est demandé qu'une fois la page affichée. Les dessins ne sont rendus que 3 s après la dernière demande.

**Avec la fiche qui suit.** Les news prennent la place de la visite : l'habitant n'est plus suivi, la fiche d'avant est remise, et l'île ramène au dernier onglet du joueur. Cadenas fermé sur une fiche suivie : la page reste, la fiche d'avant y revient.

## La carte vivante (0.9.0)

- `src/living_map.*` (sans Eden) : `Casting` habille les figures, ceux de dehors d'abord (fil `map_worker_`), `Walk` les place sur le widget d'après `live::Track`, `Visit` mène la carte à un habitant et la ramène. `module.cpp` ([WALK]) publie.
- Ordre d'un changement : sol et lumière, figures, puis la carte sans les repères des marcheurs (clé `…#m<rendu>.<troupe>`), enfin la marche. L'ancienne carte et les anciennes figures restent jusque-là (3 s d'attente au plus, choix à nous).
- Sans portrait ou sans tenue connue : pas de figure, le repère reste. Douze au plus ; personne n'est remplacé sans raison.
- Interrupteurs dans `living_map.h` : `OnTouch` (`Card`, ou `Sheet` : la fiche tout de suite), `GlideThere` (faux : la carte saute).
- Dehors ou chez lui (0.11.1, D40) : `src/live_places.*` (sans Eden) lit la mémoire par une fonction donnée, vérifie chaque étape, puis `Track` lisse. `LiveBlock` (`module.cpp`, [LIVE]) a son propre fil, toutes les 66 ms, et dort quand la carte n'est pas montrée : l'hôte permet `read_memory` depuis n'importe quel fil. Quatre dehors : 29 lectures, 6,3 Ko.
- Entre deux sauvegardes (0.12.0, D43) : `src/live_data.*` (sans Eden) lit les bulles, l'argent, la faim et les objets. `DataBlock` (`module.cpp`, [LIVE]) le fait sur le fil de la sauvegarde, toutes les 350 ms, une lecture sur trois pour ce qui est possédé et construit (`src/live_world.*`, 0.13.6), ou dès que l'argent bouge ; un écart donne un nouveau `Snapshot` de même `generation`. Le tick ne fait que donner l'hôte et écrire au journal.
- Qui est dehors a un numéro (`Walk::Number`) ; s'il change, la carte est redemandée sans leurs repères, et l'ancienne reste jusque-là. Quelqu'un dehors sans figure : `AskModels` redemande une troupe, sans redessiner le sol.
- Bulles : [SEEN] calcule la bulle de chacun à chaque tick (`SeenBlock::Over`) ; [WALK] la place contre le repère du logement (`MarkerSpots`, `Walk::BubbleAt`), ou au-dessus de la figure si l'habitant est dehors. Vingt-quatre widgets `bubble{i}`, l'image de 74 px de la fiche.
- Teinte des figures : mesurée sur des captures du jeu (22 h 19, 7 h 37, 14 h 16), peau et chemise blanche du même habitant. Nuit 0,24 / 0,56 / 0,90 ; matin 0,95 / 0,95 / 1. L'application aux autres tenues est une supposition, conforme à l'œil sur un second habitant.
- Sons : lus par `map_worker_` avant la carte, par morceaux de 1 Mo ; joués par leur propre fil. `SE_UI_Down_Short` (commande visible qui ne peut rien faire) et `SE_UI_Decide5_b` (logo) sont des choix à nous, comme l'icône d'attente en jaune (blanche dans le jeu, invisible sur notre cadre).
- Tests hors Android : `TLC_MINUTE` (minute du jour), `TLC_HEARD` (les sons demandés dans le journal).

## Bulles et fiche qui suit (0.9.0)

- `src/thoughts.*` : type (table `TroubleParam`), fin, courbes, clés `module:tlc:mark:<type>:<dessin>:<côté>`. Dessin : `GameArt::Marker`.
- `src/name_match.*` lit le nom sur une copie de l'image, sur son propre fil (`SeenBlock::Run`). `resident_seen.h` exige deux copies d'accord, puis `ContextNav` tourne la page ; `FollowVisit` choisit la fiche et rend celle d'avant.
- Nom net, mais de personne dans la sauvegarde (`NameCrop::Whole`, ronds Y et X visibles) : `Visit::Claim` dit « aucun contexte », et la page part comme au retour de l'île
  (deux copies des mêmes lettres, 600 ms, doigt et cadenas respectés). Main du jeu sur le nom, réplique, fondu : rien n'est dit, la fiche reste.
- Une bulle : un widget, 16 images par type et par côté (`Drawings`). Souffle, points et trait y sont déjà ; deux bulles qui se croisent restent entières.
- Plus aucune copie de l'image du jeu : comme pour une boutique, la fiche suivie est rendue après 30 s. Au retour d'une pause, ce qui avait été lu avant elle est oublié.
- Page tournée alors qu'une autre fiche était ouverte : celle-ci reste cachée (`sheet_veiled_`) jusqu'à la bonne.
- Avec la petite carte de la page Île : si le jeu montre un habitant, la petite carte se ferme, la page Habitants prend sa place, et l'île revient telle qu'elle était.

## Langues (0.9.0)

`Companion::Speak` lit polices, mots et catalogue sur le fil de la sauvegarde, puis remplace tout avec le nouvel instantané ([LOCALIZATION](LOCALIZATION.md)). Toute image qui contient un mot porte la langue dans sa clé ; `tools/build.py` refuse les autres.
