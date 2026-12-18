# Décisions

## D1 — La sauvegarde d'abord (2026-12-14)
**Choix :** fonder les premières phases sur les fichiers de sauvegarde, via le service officiel d'Eden Duo.
**Pourquoi :** environ 5 000 champs, aucune adresse mémoire, lecture seule garantie par l'ABI, peu sensible aux mises à jour.
**Coût :** données aussi fraîches que la dernière sauvegarde ; pas de position des Mii.
**Suite :** la mémoire fournira les mêmes clés au même modèle.

## D2 — Module C++ natif (2026-12-14)
**Choix :** module compilé plutôt que manifeste seul.
**Pourquoi :** seul un module accède à la sauvegarde, décode les formats du jeu et produit des images.

## D3 — GPL-3.0-or-later (2026-12-14)
**Pourquoi :** Eden Duo et ses décodeurs réutilisables sont en GPL-3.0. Le code AGPL de `ltd-save-editor` n'est pas copié :
le format a été réimplémenté à partir de ses caractéristiques, puis vérifié sur une vraie sauvegarde.

## D4 — Canevas 1240×1080 (2026-12-14)
**Pourquoi :** taille réelle de la surface secondaire d'Eden Duo sur le Thor, relevée dans ses journaux. Pas de mise à l'échelle.

## D5 — Build sans CMake (2026-12-14)
**Choix :** un script Python appelle le NDK et MSVC.
**Pourquoi :** peu de fichiers source, aucun outil à installer.

## D6 — Version minimale du runtime au plus juste (2026-12-14)
**Choix :** `min_runtime` 18 pour le PoC. L'augmenter seulement avec une fonction qui l'exige (24 pour la relecture de texture).

## D7 — Le module dessine des images entières (2026-12-14)
**Choix :** fiche, lignes, cartes et bouton sont rendus par `game_art.cpp`, texte compris. L'hôte ne fait que les assembler.
**Pourquoi :** couleurs linéaires, contours de texte et motifs du jeu impossibles avec les widgets. Clé = empreinte du contenu : rien n'est refait si rien ne change.
**Vague :** 310 colonnes de 4 px déplacées par `y_bind`, à bord lissé, car chaque nouvelle image repeint toute la page.

## D8 — Décodeur zstd écrit pour le projet (2026-12-14)
**Choix :** `zstd_decode.cpp`, sans dictionnaire, somme de contrôle ignorée.
**Pourquoi :** l'hôte ne décompresse pas. Identique à Python sur 554 fichiers du jeu (contenu comparé sous 3 Mo, taille au-delà).
Polices : `stb_truetype` (domaine public ou MIT).

## D9 — Portraits découpés dans l'image du jeu, gardés en fichiers (2026-12-15)
**Choix :** copie de l'image finale par `texture_readback`, lecture seule, découpe de la « Liste des habitants ». Chaque case est reconnue
par le nom écrit dessous, redessiné avec la police du jeu ; au moindre doute, pas de portrait.
**Conservation (choix de l'utilisateur) :** un fichier par habitant (169 Ko) dans `<données d'Eden>/dualscreen/persist/<titre>/portraits`,
là où l'hôte garde les réglages des companions. Nom du fichier = empreinte (île, case, nom), sans nom lisible. Seule écriture du module.
L'hôte ne donne pas ce chemin : il est déduit de l'emplacement du module. S'il est inattendu, rien n'est écrit.
**Écartés :** redessiner les Mii (long), chercher les textures en mémoire (rien trouvé).

## D10 — Carte dessinée par le module depuis les icônes du jeu (2026-12-15, complété par D19)
**Choix :** une image de 16 px par case (1920 × 1280 ; 20 px et 2400 × 1600 depuis la 0.6.0, soit 15,36 Mo : sous la limite de 4096 px
et 16 Mio de l'hôte, vérifiée par un `static_assert` dans `island_map.h`), car l'hôte échantillonne au plus
proche : elle s'ouvre à 1 px par px d'écran. Sols mesurés sur leurs icônes, objets en icônes, maisons avec bulle et visage.
**Nôtres, faute de modèle dans le jeu :** bulle de 4 cases de large (1/40 de case par unité du layout), herbes folles masquées,
hachures pour un sol inconnu, façade omise pour une maison partagée par deux types. **Écarté :** couleurs choisies à la main.

## D11 — Plats de la fiche : bouton d'échange et règle unique d'anti-spoiler (2026-12-15)
**Choix :** comme le jeu, « Préférés » et « Détesté » prennent la place des relations (bouton « Autres classements », animation
`FoodListIn` : relations et cadre blanc à 0, plats à 255 en 10 images). « Méga / Super préféré » reste toujours visible.
Les faits (âge, humeur, tenue, logement) passent dans une colonne de droite qui est la nôtre.
**Anti-spoiler :** une seule règle pour les 7 cases : plat montré seulement si le joueur l'a déjà donné (`GivenFlag[TemporaryId]`),
sinon « ????? ». Le mot vient de l'écran de liste des plats du jeu ; son emploi sur la fiche est probable, pas prouvé.
**Écartés :** une fiche qui défile (illisible sur 1080 px), afficher les plats classés sans condition (rapport : non prouvé).

## D13 — Page Relations : une étoile autour d'un habitant, disposition partagée (2026-12-15, fiche remplacée par D18)
**Choix :** comme `Island_RelationGraphMulti_00`, un habitant au milieu et ses liens en étoile, pas tout le réseau à la fois (illisible
à 30). La disposition (`src/relations.cpp`) est pure et déterministe : le module la recalcule au toucher (`$tap` sur l'image entière,
`RelationAt`) et `GameArt` la dessine, sans table de positions publiée. Tailles des visages, anneaux et marges : les nôtres.
Une image par habitant du milieu (`rel.graph`) et une par paire (`rel.pair`), clés = empreinte de ce qu'elles montrent.
**Mots :** sous les noms jusqu'à 8 voisins (le jeu les pose sur ses traits, plus longs que les nôtres : chevauchements), légende au-delà.
**Écartés :** tout le réseau en un graphe à ressorts (illisible, instable d'une sauvegarde à l'autre), des zones de toucher publiées
par voisin (70 widgets de plus par page), les flèches à sens unique d'`Island_RelationGraph_01` sur le graphe (amour secret : spoiler ; montrées depuis D44).

## D12 — Inventaire lu sur le fil des images, une image par objet (2026-12-15)
**Choix :** le module garde `Player.sav` dans l'instantané ; l'image du papier d'une catégorie déclenche, sur le fil des images, la
lecture de tout l'inventaire (catalogue partagé avec la carte), une fois par sauvegarde. `sample` ne fait que publier les clés prêtes
(`inv.t{i}`, 500 au plus). Chaque objet est une image de 232 × 246 dont la clé est l'empreinte de ce qu'elle montre : un objet inchangé
garde son image. Grille de l'hôte (`repeat_cols`), défilement et rognage par l'hôte.
**Écartés :** une seule grande image par catégorie (défilement impossible sans la redessiner), le nom seulement dans une bulle au
toucher comme le jeu (une action et une image de plus par toucher ; à revoir).

## D14 — Langue de repli du catalogue (2026-12-15)
**Choix :** si `Player.LastRegionLanguageID` n'a pas d'archive `Mals/` (USpt, EUru, EUpt), le catalogue lit EUen pour une langue EU*, USen sinon.
**0.9.0 :** tout le companion parle alors EUen, catalogue compris ([LOCALIZATION](LOCALIZATION.md)).
**Pourquoi :** afficher un nom du jeu plutôt que rien ; ce que fait le jeu lui-même est inconnu ([REVERSE_ENGINEERING](REVERSE_ENGINEERING.md)).

## D15 — Changement de page par parité d'un compteur (2026-12-15, remplacé par D17)
**Choix :** pour ouvrir une page depuis le module (toucher une maison ouvre Habitants), le module change la parité de `nav.residents`
ou `nav.map`, suivie par deux `page_binds` de l'hôte (`mod_pages.cpp` d'Eden Duo). La page affichée se lit par `__page`.
**À vérifier :** sur le Thor, pas encore essayé hors de l'hôte simulé.

## D16 — Quatre onglets, anti-spoiler permanent, titre de l'île du jeu (2026-12-15)
**Choix :** quatre pages et onglets (Île, Habitants, Relations, Objets) ; la page Plus disparaît. L'anti-spoiler n'a aucun
réglage : la règle est dans le code (`profile.cpp`, D11) et rien ne l'affiche. La page Île n'a plus de liste : un cadre avec le
titre et une carte de 1200 × 800 ; la liste reste sur Habitants et Relations, en rangées plus larges (276 × 80, toucher jusqu'à x 300).
Titre : le texte du jeu `LayoutMsg/Menu_IslandInfo_00.msbt` / `IslandName` (« île <nom> » en EUfr), première lettre en majuscule
comme le jeu en tête de ligne (`ShopName` : « Île <nom> »), donc « Île <nom> », sans « d' » ; nom inconnu : pas de titre, l'argent seul.
**Écart au cahier :** il prévoyait cinq onglets dont Plus (§7, l. 574-580) et les habitants en colonne sur l'Île (§8.1) ; la demande
récente de l'utilisateur l'emporte. Retirés aussi : les mentions « D'après la dernière sauvegarde », le titre « Relations » de sa carte
et sa phrase d'aide, la légende de la carte. La mention « non officiel » (cahier l. 1789) reste dans le README.
**À nous :** tailles et marges du cadre, du titre et des rangées ; à vérifier à l'œil sur le Thor.

## D17 — Les onglets passent par le module : `nav.tab` et le `ListSwitch` du jeu (2026-12-15)
**Choix :** remplace D15. Les onglets sont des actions du module (`tab`), comme les pages ouvertes par le module (maison, centre
des relations, bouton « Carte »). Le module efface le contenu (`ui.fx`), publie `nav.tab` (0 à 3) à l'image 4, et quatre `page_binds`
tournent la page sans transition de l'hôte ; le contenu revient quand `__page` montre la page. Détail : [MOTION_DESIGN](MOTION_DESIGN.md).
**Pourquoi :** le jeu efface seulement le contenu (`ListSwitchOut/In`) et n'a pas de vague ; le fondu de l'hôte dessinait les deux pages
sur le fil du tick ([PERFORMANCE](PERFORMANCE.md)).
**À nous :** l'attente de 300 ms, le groupe invisible qui force 60 images/s. **À vérifier :** sur le Thor.

## D18 — Page Relations : fiche ancrée en bas, toile décalée (2026-12-15)
**Choix :** remplace la fiche de 876 × 300 de D13. Fiche compacte (852 × 160) en bas ; toile dessinée une seule fois, 88 px plus bas sans
fiche. Jusqu'à 17 liens, rien n'est caché ; au-delà, les visages auraient fait moins de 66 px : la toile garde tout le champ et la fiche
recouvre des visages.
**Recentrage :** les deux visages glissent quand le nouveau milieu est un voisin ; la toile ne change qu'à l'opacité 0.
**À nous :** tout, sauf les courbes citées dans [MOTION_DESIGN](MOTION_DESIGN.md). **Écarté :** `src_fade_ms` (voir KNOWN_ISSUES).

## D19 — Carte dessinée avec les modèles du jeu, sur notre propre fil (2026-12-15)
**Choix :** la carte rapide de D10 s'affiche d'abord, puis celle des modèles la remplace (`src/bfres`, `raster`, `map_scene`). Les cases ne
bougent pas : touchers et positions restent les mêmes.
**Pourquoi un fil à part :** l'hôte n'a qu'un fil d'images ; un dessin de plusieurs secondes y bloquerait tout le reste.
**Porte passée sur PC :** 1,5 s et 80 Mo au plus ; pic de 75,7 Mo compté par le code (sans les tampons passagers), 15,4 Mo gardés ensuite.
**Échec :** nouvel essai toutes les 2 s, 5 au plus, puis la carte rapide reste. **À mesurer :** sur le Thor. **Écarté :** rendu à chaque nouveau visage (les bulles sont posées après).

## D20 — L'indice d'opacité est l'opacité (2026-12-15)
**Choix :** chaque image teintée reçoit une table de 256 opacités ; le module publie une valeur de 0 à 255. Remplace la table des produits
de courbes (`FxAlphas`), où une valeur oubliée rendait l'image opaque. **Coût :** manifeste empaqueté d'environ 115 Ko (limite : 4 Mio).

## D21 — Montrer sur la carte (2026-12-15)
**Choix :** la vignette du logement et un bouton sur la fiche d'un objet posé ouvrent l'Île, centrée au zoom 3. Plusieurs exemplaires : le
suivant à chaque toucher. La vue reste là après une sauvegarde : la ramener aux maisons dérangerait le joueur.
**Bouton :** jumelles de la « vue d'en haut » de l'éditeur d'île (`IconIslandToolBirdView`), sur la goutte des catégories ; place et taille à nous.
**Écarté :** une pulsation à l'arrivée (aucune courbe relevée), un texte.

## D22 — Companion contextuel d'abord (2026-12-15)
**Choix de l'utilisateur :** la page du bas change selon ce que le joueur fait dans le jeu ; le menu construction la transforme en outil
de construction de l'île, les magasins en page de boutique. Puis : atelier de création, logo animé, page verrouillable, présentation GitHub.
**Abandonnés :** centre de notifications, agenda, statistiques, favoris, recherche, liste de souhaits.
**Écart au cahier :** §12, §17, §20 et les favoris et recherches des §9, 13, 14, 15. La demande récente l'emporte.

## D23 — Huit pages, et une version 0.8.0 pour les phases 8, 10, 11 et 12 (2026-12-15)
**Choix de l'utilisateur :** tout construire, puis essayer en une fois sur la console. Chaque page s'ouvre aussi à la main : une couleur mal prédite ne la rend pas inutile.
- Huit pages. Les quatre onglets sont resserrés à 270 px pour laisser au cadenas sa place, la même partout. Sur une page sans onglet, l'icône de retour du jeu remplace les onglets.
- Ouvertures à la main : bouton rond sur la carte (seulement si le joueur a déjà modifié son île, `Player.LastIslandEditTime`), bouton sur la carte d'une boutique ou de l'atelier, catégorie Créations.

## D24 — La page suit le jeu, sans jamais deviner (2026-12-15)
- « Inconnu » ne veut jamais dire « fini » : la construction n'a pas de limite de temps, une boutique non reconnue est gardée 30 s.
- Une boutique demande deux signes, son papier et son porte-monnaie. L'atelier n'en a qu'un, partagé avec l'éditeur de Mii : jamais seul.
- Un onglet choisi à la main gagne jusqu'à la fin du contexte. Le cadenas empêche toute page tournée par le jeu.
- Une page attend ses images 900 ms au plus avant de paraître.

## D25 — L'outil de construction (2026-12-15)
- Réel en orange, prévu en bleu, impossible en rouge, place vidée pâle à bord pointillé. Le jeu n'a pas de plan, donc pas de couleur pour lui : le bleu est à nous.
- Une pièce choisie assombrit tout ce qui ne peut pas la recevoir. C'est la dernière sauvegarde qui parle : après 30 s de construction possible sans nouvelle sauvegarde, orange et voile pâlissent et leurs bords deviennent pointillés. « Possible » : l'éditeur du jeu est ouvert, ou la page est regardée sans qu'un écran du jeu prouve le contraire. Le joueur peut marquer des cases prises.
- Une pièce à cheval sur la terre et la plage n'est pas proposée, mais n'est pas refusée : la règle du jeu n'a pas été essayée.
- Une île que la page ne peut pas montrer (niveau, sol ou objets illisibles) : elle ne s'ouvre ni seule ni à la main, et ses boutons disparaissent.
- Le plan est le fichier du companion, à côté des portraits. Ni le jeu ni sa sauvegarde ne sont écrits.

## D26 — Boutiques et prix (2026-12-15)
- Une offre paraît seulement dans sa boutique ouverte et si le réassort lu est du même jour du jeu. Le marché est exclu.
- Prix montrés seulement pour une partie en euros avec le jeu en français d'Europe. Tenues : aucun prix dans les tables.
- Un nombre possédé se prouve : il n'est montré que si rien n'a pu changer depuis la sauvegarde. Dans le doute (écran inconnu, trou, reprise), il s'efface.
- Une boutique choisie à la main reste, jusqu'à ce que le jeu entre dans une autre.

## D27 — Boutiques : aide au choix (2026-12-16)
- Choix du joueur : dans la boutique, le bas ne répète jamais le catalogue du haut ; il dit ce qui aide à choisir. La liste ne sert plus qu'ouverte à la main.
- Une seule chose choisie à la fois. Article : ce qu'il est pour chacun. Habitant : ce que chaque article est pour lui ; aux vêtements, sa garde-robe. Retoucher annule.
- Anti-spoiler : un goût n'existe qu'une fois le plat donné à cet habitant (`GivenFlag` lu d'abord). Détesté l'emporte sur aimé. Un goût non découvert n'est ni affiché, ni publié dans une clé.
- Coche : même article **et** même couleur ; sinon la couleur possédée est montrée à côté, sans coche. Un intérieur se compare par groupe de couleurs.
- Estomac : seulement si rien n'a pu le changer depuis la sauvegarde et si elle a moins d'une heure (à nous). Acheter ne nourrit personne : la question d'achat n'efface
  pas les estomacs. Sinon il n'est pas montré, avec l'icône de sauvegarde du jeu ; sans plat aimé non plus, le visage prend le milieu (0.9.1 : la moitié vide avait l'air d'un défaut). Jamais de calcul d'après le temps écoulé.
- Pas de stock sur le comptoir : le haut l'affiche déjà, et le chiffre couvrait l'article.
- Maison partagée : quelle chambre est à qui n'est pas prouvé, rien n'est dit.
- Rien d'utile à dire (nourriture : aucun plat donné ni estomac montrable ; vêtements : aucune tenue lue ; intérieurs : aucune chambre ni façade) : la page ne s'ouvre pas seule.
  Elle s'ouvre pendant la visite si une sauvegarde lue entre-temps apporte quelque chose, sauf si le joueur a choisi un onglet. Trésors, créations, marché : jamais seule.

## D28 — Bulles de pensée à la place du « ! » (2026-12-16)
- Les dessins, les couleurs et le mouvement du jeu (`Balloon_Icon_00`). Seule la couleur est montrée : ni sujet, ni cible, ni légende.
- Type inconnu ou table illisible : bulle blanche, jamais une couleur devinée. Fin dépassée à l'horloge de la console : plus de bulle, sans attendre une sauvegarde.
- Sur la carte, elle suit la figure. Le repère d'un logement n'en porte une que pour qui n'a pas de figure. Taille et place exactes : à nous.

## D29 — La fiche suit le nom, et rien d'autre (2026-12-16)
- Le jeu montre la carte d'un habitant : le nom y est lu et comparé à ceux de la sauvegarde. Viser quelqu'un, une maison ou une ligne ne suffit pas.
- Deux copies de l'image doivent être d'accord. Nom douteux, en double ou absent : la page ne bouge pas.
- Elle ne répète pas le haut : logement, tenue, relations à partir de la quatrième. Ouverte à la main, la fiche reste entière.
- Nom net qui n'est celui de personne : la fiche de l'habitant d'avant se referme. Un mauvais habitant est pire qu'aucun.
- Le doigt et le cadenas l'emportent. La carte fermée, l'onglet et la fiche d'avant reviennent.

## D30 — Les habitants marchent partout sur l'île (2026-12-16)
**Choix du joueur**, prévenu que ce n'est pas leur vraie position. Aucun texte ne dit « ici » ni « maintenant ».
- Douze au plus, sur les cases libres ; personne n'est remplacé sans raison. Sans portrait, tenue ou case libre : le repère du logement reste.
- Un toucher mène la carte du bas à l'habitant, qui s'arrête ; une petite carte s'ouvre du côté opposé. Fermée, la carte revient où elle était. L'autre
  version (aller droit à la fiche) tient à un interrupteur, `OnTouch` dans `living_map.h`. Le joueur a choisi la petite carte (2026-12-16).
- La caméra du jeu n'est jamais déplacée : il faudrait une commande ou une écriture.

## D31 — Sons et vibration (2026-12-16)
- Onze sons du jeu, approuvés à l'oreille par le joueur, au niveau du jeu (gain 1). Deux sont nos choix, pas des faits du jeu : `SE_UI_Decide5_b` pour le logo et
  `SE_UI_Down_Short` pour une commande visible qui ne peut rien faire. Silence pour le même onglet, la mer, le glissement de la carte.
- Vibration « très légère et pas systématique » (choix du joueur) : la plus légère de l'hôte, pour le cadenas, un toucher utile sur la carte, une pièce posée ou retirée. Rien ailleurs.

## D32 — Quatre lumières, pas une lumière continue (2026-12-16, soir ajouté le 2026-12-17)
- Matin, après-midi, soir (17 h à 19 h, `Evening` du jeu), nuit : les heures et les couleurs viennent des tables du jeu, réglées sur quatre captures.
- Le soir demande en plus une correction par canal, réglée sur la seule capture de 18 h 28 : la table seule y est trop jaune. Les autres heures n'en ont pas la même.
  Passer de l'une à l'autre en continu serait donc inventé : on garde des moments.
- L'interface ne change pas avec l'heure. Les fenêtres ne sont jamais allumées : elles diraient qui est là.

## D33 — Une page pour les news (2026-12-16)
**Choix du joueur** : le globe terrestre avec les lettres MiiNews, en sachant que cette composition est à nous ; le jeu ne les montre pas ainsi.
- Elle s'ouvre seule, sans bouton pour y aller, et rend la page d'avant. Aucun texte de la news n'est répété.
- Les signes d'un habitant de face sont lus avant ceux des news, les news avant la construction.
- Cadenas et doigt l'emportent, comme ailleurs. Cadenas fermé sur elle puis redémarrage : l'île, comme pour une boutique.

## D34 — Qui a une bulle est chez lui (2026-12-16, précise D30)
**Pourquoi :** au premier essai, le joueur a vu les Mii au mauvais endroit. Le jeu montre un repère sur la maison de qui est chez lui, la bulle à côté ;
nous faisions marcher tout le monde, bulles comprises.
- La sauvegarde ne dit pas qui est chez lui ([DATA_MODELS](DATA_MODELS.md)). La bulle, elle, est lue, et toutes celles vues dans le jeu étaient sur une maison.
- Les autres marchent. Certains sont en fait chez eux : le companion ne peut pas le savoir, et aucun texte ne dit où ils sont.
- La petite carte s'ouvre aussi sur un repère ou sa bulle. La maison garde la fiche entière.
- Au-delà de douze habitants, les places de marcheurs vont d'abord à ceux qui n'ont pas de bulle.
**Écartés :** tirer au sort qui rentre avec les proportions du jeu (encore une place fausse) ; garder les bulles sur les marcheurs (contraire au jeu).

## D35 — La vague des boutiques du jeu change toutes les pages (2026-12-16, remplace le fondu de D17)
**Demande du joueur :** une belle transition en vague à chaque changement de page.
**Choix :** `Menu_ShopFade_00`, que le jeu montre lui-même en entrant dans un lieu, avec ses courbes, ses masques et ses couleurs. Détail : [MOTION_DESIGN](MOTION_DESIGN.md).
- La page tourne cachée ; ses images arrivent dessous. Une page avec ses fichiers n'attend donc plus avant de partir, quand on la demande à la main.
- Le fondu de D17 reste pour les premières secondes et si ces fichiers manquent.
**Écartés :** une vague dessinée en une image par tick (trop d'octets) ; un bord en sinusoïde ; `src_fade_ms` ; le logo du lieu au milieu.
**À vérifier :** durée et fluidité sur le Thor.

## D36 — La caméra du jeu pourra être déplacée, et rien d'autre (2026-12-16, précise D30)
**Accord du joueur**, pour qu'un toucher sur une figure amène l'écran du haut sur ce Mii. **Rien n'est construit.**
- Seulement la position ou la cible de la caméra. Jamais l'argent, les objets, les relations ni la sauvegarde.
- Seulement une fois l'adresse prouvée par lecture et notée dans [MEMORY_MAP](MEMORY_MAP.md), pour un build ID connu ; sinon la fonction est éteinte.
- Il faut d'abord la vraie place des Mii, cherchée par un paquet de sonde qui ne fait que lire.

## D37 — Le bas appuie sur les touches du jeu, jamais de lui-même (2026-12-17, remplace le besoin de D36 si l'essai réussit)
Le joueur veut qu'un toucher sur un Mii en bas amène l'écran du haut sur lui. La liste des Mii du jeu (Y) le fait déjà : A sur un nom y va. On la parcourt à sa place.
- **Aucune écriture en mémoire.** Les actions `button` d'Eden Duo enfoncent la manette virtuelle ; la vraie manette continue de marcher.
- **Seulement à la suite d'un toucher** (250 ms au plus). Jamais au démarrage, par un minuteur ou parce que le jeu change d'écran. Tout autre toucher en bas arrête tout.
- **L'écran est vérifié avant et pendant.** Écran inattendu, image trop vieille ou délai dépassé : touche relâchée, arrêt. Module détruit ou écran du bas caché : l'hôte relâche en 2 ticks.
- **A** n'est accepté que dans la liste des Mii, le nom voulu lu sous le curseur, dans la construction, sur un habitant reconnu (maintenu : le prendre), sur la ligne voulue du menu et sur le disque voulu des cadeaux.
  Dans une boutique, la croix seule est acceptée, quel que soit le demandeur ; jamais A dans un tiroir de cadeaux (« Acheter »). Plus et Minus n'existent pas. Achat, vente, suppression, sauvegarde et dialogues restent au joueur.
- **Boucle fermée.** L'ordre de la liste n'est pas prouvé : chaque case atteinte est vérifiée par le nom que le jeu écrit. Un ordre différent coûte du temps, jamais un mauvais Mii.
- **B, une seule fois, à l'arrivée** (0.11.1) : quand l'image prouve l'arrivée et montre encore cette liste, l'habitant voulu en ambre. On vérifie ensuite que l'île est revenue ; jamais un second B, qui ferait sortir de la maison.
  Deux films du jeu le prouvent : liste partie en 0,2 s, caméra immobile, dehors comme chez l'habitant (pied d'écran : « B » retour, « A » maintenu pour prendre). Les suites d'un trajet partent liste fermée.
- Redemander ce qui est déjà en route ne relance rien.
- Écarté : écrire la caméra (D36), dont l'adresse n'est pas trouvée. D36 reste accordée et non construite.

## D38 — Les outils de dessin en bas, les traits en haut (2026-12-17)
Le joueur dessine au doigt ou au stylet sur l'écran du haut, que le jeu accepte. Il veut ses outils en bas, comme la palette d'une tablette. L'hôte n'envoie que des touches : chaque outil passe par un raccourci du jeu.
- **Annuler et rétablir partent tout de suite** (L et R, un seul appui, rien ne s'ouvre) : les seuls permis pendant un trait, que le module ne voit qu'après coup.
- **Outil ou couleur : en boucle fermée.** X ou Y, la croix, A. On attend d'abord que la toile ne change plus ; un trait qui commence arrête tout.
- **A** n'est accepté que si la surbrillance vient de suivre notre croix jusqu'à ce qui est voulu. Déjà dessus, on s'en écarte puis on revient : un dialogue ouvert devant ne répondrait pas. Ailleurs, A poserait un point.
- Jamais Plus (finir), Minus (arrêter), B ni un dialogue ; « Tout effacer » est dans les réglages de la gomme, où rien ne va.
- La page montre ce que l'image dit : outil et couleur en service, pâle ce que le jeu refuse. Écran non reconnu : rien n'est permis.
- Éteint, faute d'image : les outils du mode simple. Pas construits : tailles, zoom, plein écran, grille, « Raccourci ZL / ZR » ([REVERSE_ENGINEERING](REVERSE_ENGINEERING.md), « L'écran de dessin »).

## D39 — Le journal de l'île ne dit que ce que deux sauvegardes prouvent (2026-12-17)
**Demande du joueur :** savoir ce qui a changé sur l'île. Page `journal`, sans onglet, ouverte par un bouton rond de la page Île.
**Choix :** comparer chaque sauvegarde à la précédente (`src/journal.*`), jamais lire le journal interne du jeu (`MiiHistory`) : il contient des secrets.
- Racontés : arrivée, départ, amis, en couple, mariés, les trois ruptures, dispute, déménagement, vie commune, niveau, premier bâtiment d'une sorte, plat adoré ou détesté découvert.
- **Amour à sens unique et déclaration : jamais.** Un lien ne compte que si les deux le disent. Un goût ne compte que si le plat a été donné. Une simple rencontre n'est pas racontée.
- **Naissance : non racontée**, rien ne la prouve dans nos sauvegardes. Une arrivée dont la fiche a un parent montre ce parent, comme la fiche du jeu.
- La première sauvegarde ne raconte rien. Sans heure dans la sauvegarde, la ligne est sous les deux dates, « 16 – 19 décembre » : quelque part entre ces deux sauvegardes.
- Temps de jeu ou compteur du journal interne en recul : sauvegarde plus ancienne, les lignes trouvées après elle s'effacent. Un fait plus vieux que la dernière sauvegarde mais absent d'elle : autre branche, repère refait sans rien dire.
- Un fichier par île (`journal_<Player.FirstBootTime>.bin`, à côté des portraits), 300 lignes, version et somme de contrôle, écrit à part puis renommé. Abîmé : le journal recommence, sans fausse ligne.
- Toucher une ligne mène l'écran du haut au Mii (D37) ou montre le bâtiment sur la carte.
**Écartés :** heure inventée ; récit du passé d'après `TypeSetTime` (avant la première utilisation) ; notifications.

## D40 — Les habitants de la carte sont où le jeu les met, ou ne marchent pas (2026-12-17, remplace le choix des places de D30 et D34)
**Demande du joueur, répétée :** les Mii du bas au même endroit que ceux du haut.
**Choix :** lire leur place dans la mémoire du jeu, en lecture seule ([MEMORY_MAP](MEMORY_MAP.md)), 15 fois par seconde, seulement quand la carte est affichée.
- **Plus aucune promenade inventée.** Build inconnu, vérification échouée, jeu ailleurs que sur l'île : les figures restent 2 s où elles étaient, puis chacun a son repère sur sa maison, immobile. Une ligne du journal dit pourquoi (`TLC live`).
- Une identité n'est crue que si le numéro **et** le nom en mémoire sont ceux de la sauvegarde. Une entrée non reconnue : personne n'est dit chez lui à cause de cette lecture.
- À l'écran 150 ms de retard, pour glisser entre deux lectures ; jambes seulement si la place change ; un saut de plus de 0,75 case entre deux lectures n'est pas un glissement.
- Une bulle suit son habitant s'il est dehors ; sinon elle reste contre sa maison. D34 ne sert donc plus à deviner qui est chez lui.
- Toujours douze figures au plus. Le treizième dehors, ou celui dont on n'a pas encore le portrait, garde le repère de sa maison.
- Un habitant arrivé depuis la dernière sauvegarde n'est pas montré.
**Écartés :** promenade de secours ; place de la dernière lecture gardée longtemps ; lecture dans `sample` (fil du jeu).

## D41 — La vague du jeu suffit pour changer de page (2026-12-17)
**Demande du joueur :** le bas tournait en retard sur le haut en entrant dans un bâtiment et en en sortant.
**Choix :** la vague de couleur du jeu, lue une fois, ferme la nôtre tout de suite (`src/doorway.h`). Elle reste fermée jusqu'à ce que l'image montre la suite, et que les images de la page soient là.
- Sur l'île, la vague d'un lieu est une entrée. Dans la page de ce lieu, la même vague est une sortie. Celle de l'entrée, relue, ne compte pas : il faut avoir lu la boutique entre les deux.
- **3 s au plus.** Rien ne vient : retour à la page d'avant, une fois. Lieux sans page à nous : rien ne bouge.
- Cadenas fermé, doigt posé, trajet de touches en cours : règles inchangées.
- Copies de l'image : l'hôte en accepte deux par seconde glissante ; sur l'île et dans une boutique, une toutes les 520 ms, régulièrement. Deux copies rapprochées laissaient ensuite presque une seconde sans rien lire (jusqu'à 992 ms de retard mesurés sur PC).
- Même courbe et même durée que `Menu_ShopFade_00` ; seule la partie invisible de l'ouverture (images 5 à 13) va deux fois plus vite.
**Écarté :** lire la vague plus souvent (refusé par l'hôte) ; deviner l'entrée avant que le jeu la montre.

## D42 — Faire un Mii : le bas choisit l'outil, le joueur choisit le visage (2026-12-17, remplacée par D45)
**Demande du joueur :** de vrais outils et des raccourcis pendant qu'il fait un Mii, pas une copie du haut.
**Choix :** page `mii`, ouverte par le jeu seul (`src/mii_sight.*`, `src/mii_page.*`). Elle presse la croix, Y, X et A (D37).
- **A** n'est accepté que si l'image montre la main **et** la surbrillance sur la partie ou le réglage voulu. Jamais sur une couleur : la main y va, le joueur valide.
- Jamais Plus (« Fini »), Minus (« Quitter »), B ni « Réinitialiser ».
- **Boucle fermée :** chaque touche attend une image où la main est allée là où on l'attendait. Sinon, arrêt.
- « Défaire » : un seul X, seulement quand le jeu l'affiche allumé.
- Parties : filmées. Réglages et couleurs : non filmés, montrés quand même parce qu'ils se vérifient. Trois échecs sans succès : l'outil disparaît jusqu'à la prochaine ouverture. Tout s'éteint par `MiiPage::Filmed`.
- Le compteur ne compte que nos pas. Il repart de zéro quand la partie change ou après « Défaire ».
- Visage du début : en mémoire seulement, oublié quand l'éditeur se ferme.
**Écartés :** raccourci vers la voix ou la personnalité (il faudrait quitter l'éditeur du visage) ; photo de référence (l'hôte n'ouvre ni galerie ni fichier du joueur, et le module n'a pas de décodeur).

## D43 — Entre deux sauvegardes, le bas écoute le jeu (2026-12-17)
**Demande du joueur :** une bulle arrivait en bas 190 s après celle du haut.
**Choix :** `src/live_data.*` lit dans le jeu en marche, sans rien y écrire, ce que la sauvegarde dit aussi ([MEMORY_MAP](MEMORY_MAP.md)). Environ trois fois par seconde, sur le fil de la sauvegarde.
- Deux sources : l'habitant lui-même, et le magasin de données du jeu. Celle qui ne dit plus comme la sauvegarde a changé ; l'habitant d'abord.
- Une valeur compte quand deux lectures de suite la disent : à l'écran en moins d'une seconde, enlevée aussi vite.
- **Suivis :** bulles, argent, faim, objets possédés ; depuis la 0.13.3, bâtiments, sols et maisons. **Corrigé en 0.13.4 :** argent, objets et carte viennent du magasin, qui n'est à jour qu'en sauvegardant (console) ; en direct, il ne reste que ce que l'habitant porte. Un interrupteur par groupe (`Follow…`). **Pas les relations** : le jeu pourrait changer un lien avant d'avoir montré la scène.
- Objets : tous ou aucun, tous les 5 s ; jamais une partie de l'étagère de maintenant et une partie d'avant.
- Build inconnu ou vérification échouée : la dernière valeur sûre reste, la sauvegarde à défaut. Une nouvelle sauvegarde remet tout à plat.
- Le magasin n'est cru que si ses noms sont ceux de la sauvegarde, place par place.
- Une bulle n'est montrée que si son identifiant est dans la table du jeu. Couleur seulement, comme avant.
- Le journal de l'île ne lit que des sauvegardes (D39).
- **D40 corrigé :** un habitant est reconnu par son nom, plus par son numéro. Une entrée de la liste dans un autre état ne fait plus perdre les autres, mais personne n'est alors dit chez lui.
**Écartés :** relire la sauvegarde plus souvent (elle n'est pas écrite) ; tout republier depuis le magasin (fraîcheur non prouvée).

## D44 — L'amour secret se montre, comme le jeu le montre (2026-12-17)
**Demande du joueur :** voir les amours secrètes, qu'il a vues dans le jeu.
**Règle étendue :** l'anti-spoiler cache ce que le jeu tait. Ce que le jeu montre lui-même au joueur peut être montré.
- **Prouvé :** en tenant un habitant près d'un autre, le jeu écrit « Amour secret » au-dessus de celui qui aime, avec sa flèche rose et son espoir (capture privée).
- **Déduit :** le joueur l'apprend quand cela arrive. Dans `MiiTouchReactionParam`, seules trois réactions à un échange avec lui l'allument (`FallInOneSideLove`, `ChangeOneSideLove`, `FightSuccessOneSideLove`).
- **Fiche de la personne aimée :** elle le dit aussi. `TypeLove` a quatre images (rien ; fond et étiquette ; étiquette seule ; les deux, plus rouge) et `ReplaceMsg/RelationState` trois mots (« Amour secret », « Femme qui l'aime », « Amour mutuel »). L'accord entre les deux est déduit, pas vu dans le jeu.
- Mots du jeu seulement, dans sa langue ; sans eux, rien. Jamais pour deux personnes en couple ni qui ne se sont pas rencontrées (choix à nous).
- **Page Relations :** fiche de paire d'après `Island_RelationGraph_01` : deux flèches, le ressenti dedans, le lien au-dessus, le nuage sur celui qui aime. Sur la toile, le ressenti remplace le nom du lien, que la couleur et la fiche disent déjà.
- Jusqu'à 25 liens, la toile tient au-dessus de la fiche : deux anneaux à partir de 18, visages de 66 px au moins.
- Le journal de l'île n'en dit toujours rien (D39).

## D45 — Faire un Mii : un suivi, aucun bouton (2026-12-17)
**Demande du joueur, après essai de la 0.12.0 :** les raccourcis et la photo ne servent à rien ; le haut fait déjà tout très bien.
**Choix :** la page `mii` n'appuie plus sur rien et ne se touche pas. Elle montre la partie ouverte, les seize personnalités avec qui les a déjà, et celle que donnent les réglages du profil.
**Compteur des réglages (« +3 ») :** il comptait nos propres appuis ; sans eux, rien ne le nourrit. L'hôte ne dit pas les touches du joueur. Il reviendra quand la valeur du réglage sera lue dans le jeu : il faut un relevé de mémoire fait dans l'éditeur. Aucun nombre deviné en attendant.
**Complétée en 0.13.2 :** la valeur est lue. Une rangée montre les réglages de la partie ouverte, en crans depuis l'ouverture de l'éditeur ; la hauteur est retournée, plus haut compte en plus. Rien à toucher ; rien si la lecture manque.

## D46 — La carte se voit à 45° ; plus de cadenas (2026-12-17)
- Le rendu pose une unité de hauteur sur une unité de sol, sur des cases carrées : c'est une vue à 45° étirée de 1,41. L'image finale est donc resserrée de √½ (`MapSquash`), après le rendu et avant les repères, qui gardent leur forme.
- La page de construction garde ses cases carrées : c'est un plan.
- L'image reste en 2400 × 1600 ; l'hôte borne la vue à la mer (`pan_bounds`, zoom 1,42 au moins). `MapV` et `MapRow` sont le seul passage entre cases et image.
- Cadenas retiré à la demande du joueur (D15 et suivantes : lire sans lui). Un doigt posé et un onglet choisi à la main l'emportent toujours.

## D47 — Les traits du jeu au-dessus d'un habitant (2026-12-17)
**Demande du joueur :** voir aussi en bas les traits qui clignotent au-dessus d'un Mii qui l'attend.
- Seulement quand le jeu les joue, lus en direct ; jamais déduits de la sauvegarde. Dessin, couleurs, longueurs et clignotement de `Common_MiiAttention_00`.
- Ils prennent la place de la bulle de la même personne, et comptent dans le nombre de Y.
- Un nom d'effet inconnu ne montre rien. `BVIconTalk` = jaune est déduit, et dit comme tel.

## D48 — La page publique montre le jeu (2026-12-18)
**Demande du joueur :** sortir le projet pour tout le monde, avec ses images.
- Exception à « aucune ressource du jeu dans le dépôt » : `images/`, et rien d'autre. Ce sont des montages d'écrans et le logo ; aucun fichier extrait du jeu. Le paquet, lui, n'en contient toujours aucune.
- Prénoms et visages montrés avec l'accord des personnes. Nom de l'île, anniversaires et âges inventés ; aucun lien de famille ni amour secret.
- Risque accepté : Nintendo peut demander le retrait de ces images. Elles s'enlèvent sans toucher au code.
- Les images du bas sont des rendus de la 0.13.5 faits sur PC ; l'aspect n'a pas changé en 0.13.6.
