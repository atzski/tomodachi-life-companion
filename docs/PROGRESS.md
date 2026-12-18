# Avancement

## 2026-12-18 — 0.13.6 : objets et constructions en direct (tests ciblés)
- `src/live_world.*` : les sept rayons et les constructions, lus dans le jeu lui-même et mis dans une copie des fichiers de la sauvegarde, tout ou rien. Rejoué sur 18 copies : identique à l'octet près ([MEMORY_MAP](MEMORY_MAP.md)).
- `ContextPage::Owned` : les pages Bâtir et Boutique reçoivent ce qui est possédé entre deux sauvegardes.
- Journal : la ligne `TLC data` finit par `owned right, built right`, ou la raison.
- Console (75 s de jeu) : argent, objets et constructions vus avant la sauvegarde, aucun écart après elle ; 7 habitants sur 7 ; 12,5 ms au pire, hors du tick ; une lecture refusée, puis juste.
- Test complet : 58 parties sur 58 sans AddressSanitizer ; avec lui, aucune erreur de mémoire. Seules des limites de temps des tests ont changé (`Slow`).
- **Reste** : une longue partie sur la console, ce qui se passe dans une pièce, sol peint.

## 2026-12-18 — 0.13.5 : l'argent en direct (tests ciblés)
- Sonde 4 (quatre copies : île, après un achat, objet en main, objet posé). L'argent du jeu trouvé et prouvé sur dix copies de trois parties ([MEMORY_MAP](MEMORY_MAP.md)). Lu par `live::MoneyOf`, seulement quand la sauvegarde chargée est la bonne.
- Objets et carte de maintenant : trouvés ensuite (0.13.6).
- **Reste** : essai sur la console, test complet.

## 2026-12-17 — 0.13.4 : compteur de Bâtir, et ce qui n'est pas en direct (tests ciblés)
- **Prouvé sur la console** : le magasin de données suit la sauvegarde, pas le jeu (argent 273,10 → 228,60 € entre deux sauvegardes, `money 0` tout du long ; en construction, `things 0` après 8 poses). Seuls les habitants eux-mêmes (place, bulles) changent en direct.
- **Reste** : trouver où le jeu garde l'argent, les objets et la carte de maintenant. Il faut une sonde, en lecture seule : copies avant et après un achat, avant et après une pose.

## 2026-12-17 — 0.13.3 : la carte suit la construction (tests ciblés seulement, jamais essayée sur la console)
- Vu sur la console (0.13.2) : 7 habitants sur 7 justes, pas de plantage. Une maison posée après la dernière sauvegarde manquait en bas ; le portrait d'un Mii neuf aussi, la liste n'étant restée ouverte que le temps d'une copie.
- Carte et maisons relues dans le magasin du jeu toutes les 5 s (`DataBlock::FollowGround`) ; deux lectures égales, jamais une carte à moitié vide.
- **Pas prouvé** : que le jeu tient le magasin à jour dès la pose. La ligne `TLC data` finit alors par `map N`.
- **Reste** : essai sur la console, test complet, vrais films pour la page publique.

## 2026-12-17 — 0.13.2 : traits du jeu sur la carte, réglages du Mii lus en direct (tests ciblés seulement)
- Deux adresses trouvées et prouvées par cinq copies ([MEMORY_MAP](MEMORY_MAP.md)) ; le code du module, rejoué sur elles et sur les trois d'avant, ne se trompe sur aucune.
- Carte : `src/signs.*` (D47). Page `mii` : rangée des réglages (D45 complétée).
- **Reste** : essai sur la console ; voir un jour les traits jaunes et violets (ligne `TLC data`, `signs`) ; signes des habitants chez eux.

## 2026-12-17 — 0.13.1 : carte à 45°, coins ronds, plus de cadenas (tests ciblés seulement)
- Carte aux proportions du jeu (D46) ; maison reconnue aussi sans rien tenir ; page `mii` sans retour ; onglets centrés.
- Vu sur la console (0.13.0) : une bulle que la sauvegarde n'avait pas encore a été lue en direct (`TLC data`, « not as saved : to say 1 »).
- **Reste** : essai de la 0.13.1.

## 2026-12-17 — 0.13.0 : relations soignées, page Mii en simple suivi (tests ciblés seulement, jamais essayée sur la console)
- Page `relations`, fiche de paire et fiche d'habitant : flèches et mots du jeu, amour secret (D44).
- Page `mii` : plus aucun bouton ni photo (D45). Le compteur des réglages attend un relevé de mémoire fait dans l'éditeur.
- Places en direct : un habitant dont la place est en doute ne gêne plus les autres ; dans une maison, tout le monde a son repère chez soi.
- Lumière du soir (D32). Pastille des bulles : toujours nos bulles ; le jeu compte en plus les habitants aux traits jaunes, introuvables pour l'instant.
- **Reste** : essai sur la console ; test complet seulement avant de publier (demande du joueur).

## 2026-12-17 — 0.12.0 : le bas suit le jeu entre deux sauvegardes (premier essai sur la console)
- **Prouvé sur trois copies d'une partie** : un lecteur de tout champ par le hash de son nom, et les six habitants, dehors ou non ([MEMORY_MAP](MEMORY_MAP.md)). Rejoué par le code du module avec les vrais noms d'objets : tout est égal à la sauvegarde.
- **Pas prouvé** : que ces données changent avant la sauvegarde. Les copies n'ont aucun écart à montrer. La ligne `TLC data` du journal le dira.
- **Coût** : 76 à 81 lectures et 12 à 22 Ko, environ trois fois par seconde ; avec les objets et les liens, 150 lectures et 600 Ko toutes les 5 s. Temps sur le Thor : dans le journal.
- **Habitant refusé** (`TLC live`) : cause prouvée sur la console, le numéro n'est pas la place dans la sauvegarde ; le nom est juste (D43).
- **Premier essai sur la console** : lectures justes, 3 dehors sur 6. Corrigé depuis, pas encore rejoué sur la console : la marche ne s'arrête plus à chaque lecture manquée ; dans une maison, la liste du jeu n'est plus crue et chacun a son repère chez soi.
- **Nombre de bulles** : la pastille du jeu compte aussi les traits jaunes (accident, invitation, mini-jeu), que nous ne savons pas lire. Notre nombre ne change pas.
- Essais ciblés avec AddressSanitizer : mémoire simulée abîmée à chaque étape, module entier devant un jeu simulé (0,7 s à l'écran). Test complet : pas fait.
- **Reste** : une partie sur la console, une bulle qui apparaît en haut, puis lire `TLC data` et `TLC live`.

## 2026-12-17 — 0.12.0 : outils de création de Mii (fusionnée sur la 0.11.1, jamais essayée sur la console)
- Page `mii` (D42), fichiers `src/mii_*`, reconnue et ouverte par l'éditeur du jeu.
- **Prouvé par un film du jeu** (720p, rejoué par le code du module, hors du dépôt) : 18 changements de partie sur 18 annoncés par la surbrillance ; main et surbrillance d'accord 617 fois sur 621 ; A permis sur 122 images sur 124.
- **Page `dessin`, même film** : elle n'était jamais reconnue (teinte pâle et anneau de la couleur en service hors de nos bornes). Elle l'est maintenant, dialogues à part, où rien n'est permis.
- **Pas prouvé** : aucune touche n'a encore été envoyée au vrai éditeur. Réglages, couleurs et « Défaire » n'ont pas été filmés.
- Essais ciblés avec AddressSanitizer, éditeur simulé : bon chemin, surprise après chaque touche, main du joueur, maintien, fermeture au milieu. Test complet : pas fait.
- **Reste** : un film des réglages, de la palette et de « Défaire », puis l'essai sur la console.

## 2026-12-17 — 0.11.1 : la vraie place des habitants sur la carte (jamais essayée sur la console)
- La seconde sonde (lecture seule) a donné trois copies de la mémoire et un suivi de 97 s. La liste de ceux qui sont dehors, leur place, leur sens et leur nom y sont prouvés pour ce build ([MEMORY_MAP](MEMORY_MAP.md)).
- `src/live_places.*` lit et vérifie ; la carte suit, sans rien inventer (D40). Les trois copies et le suivi, rejoués par ce code sur PC : aucune lecture refusée, personne dans l'eau ni dans un bâtiment.
- Essais ciblés avec AddressSanitizer, mémoire simulée abîmée à chaque étape.
- **Pas prouvé :** une autre partie, plus de 6 habitants, entrer et sortir d'une maison, le sable, le coût sur le Thor. Le journal dit tout (`TLC live`).

## 2026-12-17 — 0.11.1 : premiers retours de la 0.11.0 (en cours, jamais essayée sur la console)
- **Logo jaune, cause prouvée** : reproduite dans le module entier devant un hôte simulé aux règles de la 1.4.2. Une image arrivée ne repeint que les widgets qui la montrent : une image refusée pendant le changement de langue n'était plus jamais redemandée.
  Le cadenas n'y est pour rien (même panne ouvert ou fermé). Le test échoue avant, passe après.
- **Test complet** : deux limites de temps dépassées dans `test_wave.inc`. Cause : deux copies rapprochées épuisaient la seconde de l'hôte. Elles sont maintenant espacées de 520 ms ; le bloc passe six fois sur six. Le test `seen` comptait une image cachée sous la vague fermée : il ne compte plus que ce qui se voit.
- **Liste Y refermée à l'arrivée** : les deux films du jeu prouvent que la caméra reste sur l'habitant, dehors comme chez lui. Chaque suite (parler, plats, vêtements, rencontre, tournée des bulles) est essayée liste fermée.
- **Vague d'entrée et de sortie** (D41) : avant, page tournée 1,0 à 1,7 s après la vague du jeu à l'entrée, 1,2 à 1,8 s à la sortie. Maintenant, il ne reste que le temps de lire l'image : environ 0,05 s au mieux, 0,6 s au pire (calculé, pas mesuré sur le Thor).
- **Images des lieux** : 391 icônes, 1 grande icône (la fontaine), 44 modèles dessinés, dont la maison et cinq panneaux de travaux ([ASSETS](ASSETS.md)).
- **Reste** : le premier essai sur la console.

## 2026-12-17 — 0.11.0 : journal, outils de dessin, icônes d'onglets, logo qui attend (assemblée, jamais essayée sur la console)
- Fusionnés : le journal de l'île (D39), les dessins du jeu sur les onglets (jeu `Cards`), le logo qui attend l'île.
- À la fusion : une ligne sans heure est datée des deux sauvegardes (« 16 – 19 décembre ») ; un visage ne se montre que si la sauvegarde affichée donne bien ce nom à cette place.
- Film du jeu du 17 décembre (720p, 56 s) rejoué dans la reconnaissance d'écran : menu X, construction et centre d'urbanisme reconnus, aucun écran pris pour un autre. Ce magasin n'avait jamais été filmé.
- Page `dessin` : les outils du jeu en bas pendant que le joueur dessine en haut (D38). Essais contre un écran de dessin simulé d'après les fichiers : chaque outil atteint en 2,9 s au plus, aucun point posé sur la toile.
- Dans le module entier, devant ce jeu simulé : un seul A par outil ou couleur, aucun si la surbrillance n'est pas lue ou ne suit pas la croix, aucun outil pendant un trait, jamais Plus, Moins ni B. Seuls annuler et rétablir partent pendant un trait.
- L'atelier n'est pas construit sur l'île du joueur : essai par le maquillage d'un Mii, qui ouvre le même éditeur ([REVERSE_ENGINEERING](REVERSE_ENGINEERING.md), « L'écran de dessin »).
- **Test complet vert du premier coup sur les sources des paquets** (vraie sauvegarde, RomFS, AddressSanitizer, 40 minutes).
- **Pas prouvé** : tout ce qui se lit sur l'écran de dessin. Il faut une image du mode artiste, une après X, une après Y, une du mode simple.

## 2026-12-17 — 0.10.0 : le bas commande le haut (assemblée, jamais essayée sur la console)
- Un toucher en bas appuie sur les touches du jeu (D37) : aller à un habitant, à la bulle suivante, en prendre un en main pour une rencontre, ouvrir ses plats ou ses tenues, ouvrir le mode construction,
  mener le curseur d'une boutique à un article, prendre et déplacer une chose en construction. Aucune écriture en mémoire.
- Deux films du jeu (720p) ont réglé ce qui restait ouvert : le nom en encre sous le curseur, l'ambre qui reste sur l'habitant suivi, la maison prise en main, le disque des cadeaux, la prise en main.
- Le nom en encre est lu juste sur toutes les images lisibles de la liste du film (agrandi : 0,20 à 0,30 d'écart, dont 0,16 à 0,20 dus au film). **Pas prouvé** : le même nom en pleine taille, plus de 6 habitants.
- Sur PC, module entier, hôte et jeu simulés : arrivée en 2,5 à 4,5 s, une touche à la fois, un toucher = un trajet, relâché quand la page change ou que le module est détruit ; refusé en construction et en boutique.
- Test complet passé une fois (vraie sauvegarde, RomFS, AddressSanitizer) : une seule vérification en échec, un nombre de mots du jeu devenu faux (466, 514 avec ceux de l'éditeur et du menu). Nombre
  corrigé dans le test, cette partie relancée seule ; le test complet n'a pas été refait. Le module n'a pas changé.
- Éteint, faute d'image : amener le second habitant, photo, pinceau. Essai à faire d'abord : [UI_SCREENS](UI_SCREENS.md), « Aller voir ».

## 2026-12-17 — 0.9.2 : vague entre les pages, fin du clignotement (essayée sur le Thor le 17 décembre)
- **Essai de la 0.9.1 sur le Thor, 16 décembre, 13 minutes.** Le joueur : logo, bulles chez les habitants et tenue de départ justes ; les figures « clignotent » parfois très vite ; il veut une vague à chaque
  changement de page, des figures là où sont vraiment les Mii, et qu'un toucher sur l'une amène l'écran du haut sur elle.
- Vague : chaque changement de page passe derrière celle des boutiques du jeu (`Menu_ShopFade_00`), à la couleur du lieu ; plus courte entre les onglets (D35).
- Clignotement : cause trouvée dans le code de l'hôte et reproduite sur PC (cache de 64 Mio, [ARCHITECTURE](ARCHITECTURE.md)). À la fusion, la vague remplissait assez ce cache pour le faire revenir quand on
  passe vite d'une page à l'autre : 73 trous en 4 essais de 2 minutes. Toutes les images des figures sont maintenant gardées en usage pendant qu'une page arrive : 0.
- Rejoué sur PC, module entier et modèle de l'hôte : les suites d'écrans des deux journaux du Thor (6 et 2 minutes ; les touchers d'onglets de l'un sont déduits), et des changements au hasard toutes les 30 ms à 2,5 s.
  Aucune page tournée à découvert, aucune image de la vague absente, aucune figure absente, jamais bloquée fermée. Images absentes : l'ancien fondu sert.
- **Pas fait :** les places réelles des Mii et le toucher qui amène l'écran du haut. La sauvegarde ne les contient pas ; il faut d'abord lire le jeu en marche.
- **Essai sur le Thor, 17 décembre.** Le joueur : la vague plaît, les figures ne clignotent plus. Son journal n'a pas été gardé : durée et coût de la vague non mesurés sur l'appareil.
- **Première sonde (lecture seule), même jour :** origine de la carte retrouvée en mémoire (162 des 174 objets posés), deux Mii en marche très probables ; ni leur identité, ni un chemin stable, ni la caméra.
- **Reste à entendre :** l'avis du joueur sur les sons et la vibration.

## 2026-12-16 — 0.9.1 : premiers retours de la console
- Carte : qui a une bulle est chez lui, comme dans le jeu ; les autres marchent à des places décoratives (D34). Comparé sur PC aux captures du même moment.
- Logo du départ : attend la première image du jeu.
- **Premier essai de la 0.9.0 sur le Thor, 16 décembre** : 7 minutes filmées et leur journal, 6 habitants. Le joueur : le jeu est resté fluide. Vu en marche, juste :
  fiche qui suit et son retour, quatre boutiques, construction, relations, objets, bulles, montants.
- Mesuré dans ce journal : carte en modèles prête 3,4 s après la carte rapide, pic compté 88,6 Mo ; carte redessinée en 1 à 8 ms ; graphes en 6 à 18 ms ;
  page d'une boutique 1,2 s après son écran d'entrée, retour sur l'île en 0,6 s. Son : sortie ouverte, aucune coupure comptée ; personne n'a dit l'avoir entendu.
- Règle des bulles comparée à cet essai : les trois habitants sans bulle ont été vus dehors, les trois autres non ; l'étiquette de leur maison montre un visage quand ils y sont.
- Corrigé d'après cet essai : tenue de départ grise, petite tenue dans une grande carte, visage seul d'un côté d'une carte vide.
- **Test complet vert sur les sources des paquets** (vraie sauvegarde, RomFS, AddressSanitizer). Deux passages avant lui avaient échoué dans `test_locate.inc` : le test ne
  connaissait pas les repères touchables, puis son hôte ne rendait pas le zoom demandé. Le module n'a pas changé pour cela.
- **Reste à voir sur le Thor :** la fin d'une bulle et la petite carte depuis un repère ; les news, les créations, une autre langue.

## 2026-12-16 — 0.9.0 : carte vivante, bulles, langues, sons (essayée sur le Thor le même jour, plus haut)
- Trois chantiers fusionnés : langues ; bulles et fiche qui suit ; marcheurs, lumière et sons. Décisions D27 à D31, détail dans [CHANGELOG](CHANGELOG.md).
- À la fusion : les vraies bulles suivent les figures, et se posent sur le repère du logement de qui ne marche pas ; « Fiche » dit dans les 13 langues.
- Sur PC, module entier face à un modèle de l'hôte : petite carte, fiche qui suit par-dessus, retour à la carte là où elle était.
- Deux relectures corrigées : page qui tourne sans ses images, bulles avant les figures, mauvaise fiche montrée un instant, fiche suivie jamais rendue
  sans copie de l'image, carte d'un bâtiment par-dessus celle d'un habitant, mer de nuit, taille des onglets, noms longs. Chaque correction a son test.
- Premier test complet, avant les corrections ci-dessous : **une vérification en échec**, `test_relation_page.inc:180` (il compte les ticks d'une entrée de 10 images). Seule,
  elle passe 14 fois sur 14 ; machine chargée, elle échoue aussi sur les sources d'avant ces corrections. Corrigé depuis (plus bas).
- Vraies captures du Thor (16 décembre) : carte de profil, ronds d'un habitant et encyclopédie reconnus ; visite rejouée sur PC, quatre habitants lus juste.
  Nom net d'un inconnu : la fiche d'avant se referme. Bulles comme dans le jeu (souffle sans le trait, points), comparées à neuf vraies.
- `test_relation_page.inc` ne dépend plus de la vitesse du PC : 8 passages sur 8 avec 16 cœurs sur 16 occupés ; à trois fois plus, d'autres délais cèdent encore.
  Test rapide et parties réelles (noms, visites, module vivant, relations, parcours) repassés.
- Page des news fusionnée ensuite (D33) : tests rapides verts ; noms, visites, module vivant, parcours et relations repassés avec le jeu sur PC.
- Dernière relecture : les 152 captures du jour rejouées par le module entier, aucun mauvais habitant montré, aucune image manquante au repos. Corrigé : les images
  des news étaient toutes redessinées pour chacune de celles que l'hôte prenait plus de 3 s après le départ de la page.
- **Test complet vert sur les sources des paquets** (vraie sauvegarde, RomFS, AddressSanitizer). Le passage précédent avait 4 échecs, tous sur les news : ce défaut.
- **Le plus incertain :** la fiche qui suit et les news n'ont jamais tourné en marche, seulement sur des captures espacées de 2 s.
- À voir sur le Thor : [ROADMAP](ROADMAP.md), point 1.

## 2026-12-16 — 0.9.0, langues (**jamais vu sur le Thor**)
- Les 13 langues du jeu, changement compris en cours de partie : [LOCALIZATION](LOCALIZATION.md). Traductions à nous, non relues par des natifs.
- Sur PC, avec le jeu : aucune lettre sans dessin dans les 13 langues, nos termes égaux à ceux du jeu, 12 changements de langue de suite.

## 2026-12-16 — 0.9.0, étape 0 : boutiques en aide au choix (**jamais vue sur le Thor**)
- Nourriture, vêtements, intérieurs : cartes des habitants et comptoir à la place du catalogue ; extérieur : le plan. Décision D27, écrans dans [UI_SCREENS](UI_SCREENS.md).
- Sur PC : tests rapides verts sous AddressSanitizer ; aperçus regardés avec la vraie sauvegarde, et avec 2, 15 et 70 habitants copiés. Test complet à relancer.

## 2026-12-16 — 0.8.0 : la page suit le jeu (paquets construits, **jamais vus sur le Thor**)
- Fait en une fois, à la demande de l'utilisateur : suivi du jeu, page de construction, six boutiques, atelier des créations, logo animé, cadenas,
  prix dans Objets, boutons qui cèdent sous le doigt, présentation GitHub. Décisions D23 à D26 ; détail : [CHANGELOG](CHANGELOG.md).
- Quatre chantiers fusionnés sur un socle commun. À la fusion : une page sans onglet attend ses images avant de paraître, icône de retour chargée d'avance.
- Sur PC : tests rapides et test complet (vraie sauvegarde, RomFS, captures) verts sous AddressSanitizer ; les deux paquets arm64 se construisent sans avertissement.
- Parcours joué avec un modèle de l'hôte (file, cache de 64 Mio) : fiches ouvertes pendant un changement d'écran, 400 gestes au hasard, aucune
  image manquante au repos, aucune clé morte.
- Écrans du jeu : 114 captures réelles converties en sRGB, aucune erreur (quatre boutiques, construction, île, menus). **Prédit, pas vu :** boutique des
  créations, rachat, atelier. Aucune création réelle dans notre sauvegarde.
- Deux relectures corrigées : nombres et offres prouvés, plan écrit à chaque changement, outils et bac agrandis, vieillissement visible, page
  Bâtir fermée aux îles illisibles, transition entre deux boutiques sans fond nu, témoin économe.
- **À voir sur le Thor :** [ROADMAP](ROADMAP.md), point 1, en commençant par le paquet témoin.

## 2026-12-15 — 0.7.0 : relations corrigées, mouvement, carte en modèles (paquet construit, pas encore vu sur le Thor)
- Retours sur la 0.6.0 : graphe resté sur l'ancien habitant, noms sans majuscule, 7 touchers refusés à 1–9 px d'un bâtiment.
- Cause du graphe : le redessin partiel de l'hôte avec `src_fade_ms` ([KNOWN_ISSUES](KNOWN_ISSUES.md)). Modélisée par un test, non filmée.
  Pour le graphe figé de la 0.5.0, la même cause est seulement probable.
- Fait : page Relations (D18), carte en modèles sur un fil à part (D19), opacités en table (D20), fiches animées, touchers tolérants,
  montrer sur la carte. Détail : [CHANGELOG](CHANGELOG.md), [UI_SCREENS](UI_SCREENS.md), [MOTION_DESIGN](MOTION_DESIGN.md).
- Sur PC : tests rapides et complets verts sous AddressSanitizer ; carte en modèles en 1,05 à 1,42 s, pic compté 75,7 Mo.
- Deux relectures adverses corrigées : fiche de paire restée après un changement d'île, toucher rejoué sur la mauvaise toile, fiche
  invisible quand l'hôte tarde, nouvel essai des modèles, arrêt plus rapide du dessin.
- **À voir sur le Thor :** liste dans [ROADMAP](ROADMAP.md), point 1. Aucun temps, aucune mémoire ni aucun FPS n'y est encore mesuré.

## 2026-12-15 — 0.6.0 : retours sur la 0.5.0 (vue sur le Thor)
- Retours appliqués : 4 onglets (D16), titre de l'île du jeu, grande carte texturée, tenue en icônes, rangées Relations élargies,
  textes superflus retirés, fiche d'objet et tri, fiche de bâtiment, fondu `ListSwitch` (D17).
- Graphe des Relations figé sur la 0.5.0 : clés du snapshot précédent servies (`previous_`), graphes voisins préchargés
  (`rel.g0..3`, `rel.ahead`), dessin ~3× plus rapide ; journaux `TLC image …` pour le vérifier sur le Thor.
- Revue adverse : carte non redessinée à chaque portrait (au plus toutes les 4 s), objets gardés à chaque sauvegarde, touchers refusés
  tant que l'image correspondante n'est pas livrée, clés de fiche liées à l'état du catalogue, échecs de carte limités.
- Les deux commandes de test sont vertes ; aperçus des 4 pages relus.
- **Sur le Thor :** graphes dessinés en 7 à 46 ms, carte redessinée en 88 à 105 ms ; le graphe restait pourtant sur l'ancien habitant (corrigé en 0.7.0).

## 2026-12-15 — 0.5.0 : cinq onglets et fondations (vue sur le Thor : 30 i/s, graphe des Relations figé)
- Cinq pages (Île, Habitants, Relations, Objets, Plus) avec la barre d'onglets du jeu (`Button_CategoryText_00`) et un fondu de 167 ms ;
  page Plus : anti-spoiler activé, lecture seule, mention « non officiel ». Carte, fiche, objets et relations : entrées ci-dessous.
- Fondations : nouveaux types du conteneur et champs lus ([DATA_MODELS](DATA_MODELS.md)) ; lecteur BYML et catalogue des tables du jeu
  ([REVERSE_ENGINEERING](REVERSE_ENGINEERING.md)) ; textures BC1/BC4/BC5 et ASTC par l'hôte, en tuiles ([ASSETS](ASSETS.md)) ;
  liste des habitants paginée (rangée 2, flèches ZL/ZR) dans la reconnaissance des portraits, testée en synthétique seulement.
- Quatre chantiers fusionnés sans conflit ; les deux commandes de test sont vertes ; module arm64 sans avertissement.
- **À voir sur le Thor :** pages et onglets, carte, fiche, objets, relations, temps de dessin, coût de `sample`, île de plus de 6 habitants.

## 2026-12-15 — Relecture de la 0.5.0 (paquet construit, pas encore vu sur le Thor)
- Relu : lecteurs BYML, BNTX, SARC, MSBT, sauvegarde, catalogue, carte, fiche, objets, relations, module et manifeste.
  Aucune lecture hors bornes trouvée ; pages du manifeste et images publiées cohérentes (positions vérifiées une à une).
- Corrigé : la page Objets ne recopie plus la liste des objets à chaque tick ; noms des valeurs de la carte faits une fois ;
  disposition des relations gardée entre deux touchers (elle se calculait sur le fil du tick à chaque toucher).
- Version 0.5.0 (`tools/build.py`, `CHANGELOG.md`) : l'archive 0.4.0 vue sur le Thor n'est plus écrasée.
- Reste : voir la liste de la relecture dans `KNOWN_ISSUES.md`.

## 2026-12-15 — Page Relations : un habitant au milieu de ses liens
- La liste à gauche choisit l'habitant du milieu (`rel_focus`, ligne surlignée) ; les gens avec qui il a un lien sont rangés autour,
  du plus fort au plus faible (ordre de `Resident::bonds`), avec le vrai portrait quand il est connu, sinon la silhouette.
- Liens tracés avec la texture `RelationMulti_L^t` du jeu (bords noirs, cœur à la couleur du lien) ; couleurs de `TypeRelation`
  d'`Island_RelationGraphMulti_00` pour le trait, l'anneau du visage et le mot (encre et contour du jeu). Mots du jeu (`ReplaceMsg/Relation`,
  au féminin si besoin). Jusqu'à 8 personnes : le mot sous chaque nom ; au-delà, une légende des couleurs sous le champ.
- Toucher un voisin : fiche de paire (876 × 300) avec deux flèches `RelationArrow_00^t` (A vers B, B vers A), le ressenti de chacun
  (`RelationMeterRank`) et « Dispute ». Le même voisin encore, ou la moitié droite de la fiche : il passe au milieu. Le milieu : sa fiche
  (page Habitants). Code : `src/relations.*` (disposition, sans Eden), `GameArt::Relations/RelationPair`, `module.cpp`.
- Anti-spoiler : seuls les liens déjà décodés (mutuels, publics) ; amour à sens unique montré depuis la 0.13.0 (D44). Liste absente :
  « Relations indisponibles » ; liste vide : « Aucune relation pour le moment ».
- Disposition testée de 0 à 69 voisins : rien hors du champ, aucun chevauchement visage + nom, chaque visage trouvé au toucher ;
  1 anneau jusqu’à 19 (visages de 144 à 66 px), 2 anneaux jusqu’à 39, 3 au-delà (66 px pour 29, 24 px pour 69) ; < 1,5 ms (Release).
- Vraie sauvegarde : 5 habitants, 6 fiches de paire ouvertes au toucher dans le test réel. Dessin sous AddressSanitizer 0,5 à 1,4 s
  (fil des images seulement). **Pas encore vu sur le Thor.**
- Aussi : le test de la liste réelle lit les noms dans la sauvegarde au lieu de les écrire dans le code.
- Limites : pas de filtre par type de lien ; un trait peut passer sous un nom de l'anneau intérieur au-delà de 20 voisins ; pas de
  ressenti sous les noms (seulement dans la fiche de paire).

## 2026-12-15 — Page Objets : l'inventaire du joueur
- Huit catégories dans l'ordre de l'inventaire du jeu (`Menu_Item_00`) : Nourriture, Vêtements, Tenues, Trésors, Objets d'extérieur,
  Sols, Styles, Créations. Barre de gouttes `Button_CategoryIcon_00` avec les icônes du jeu (`IconCat*`), papier de la liste
  (`P_Bg_00`, motif `MiiPresentBG_*` de la catégorie), grille de 5 colonnes défilante (`repeat_cols`, région `items`).
- Chaque objet : vraie icône du jeu (ASTC décodé sur le fil des images, cache commun), nom du jeu, quantité dans la bulle `N_Have_00`,
  point rouge `Common_NewSmall_00` si `IsNewlyOwned`. Code : `src/inventory.*` (sans Eden), `GameArt::ShelfBar/ItemsPaper/ItemTile`.
- Anti-spoiler : seulement `OwnNum > 0` ; jamais de case verrouillée ni de total du catalogue. « Rien en stock » (vide) et
  « ne peut pas être lue » (indisponible) sont distincts ; Créations : « pas encore lues » (UGC non décodé).
- Vraie sauvegarde : 6 / 5 / 1 / 1 / 2 / 12 / 0 objets en stock, 27 nommés sur 27, 27 icônes sur 27. **Pas encore vu sur le Thor.**
- Limites : le nom est à nous sous l'icône (le jeu le montre dans une bulle à la sélection) ; pas de bulle de détail au toucher.

## 2026-12-15 — Fiche complète : plats, estomac, tenue, âge
- Plats « Méga préféré / Super préféré » aux positions de `MiiTouch_MiiProfile_00` ; « Préférés » et « Détesté / Super détesté » dans le
  cadre des relations, échangés par le bouton « Autres classements » (`sheet_switch`), comme `FoodListIn` / `FoodListOut` du jeu.
  Code : `src/profile.*` (faits de la fiche, sans Eden), `GameArt::Sheet` et `GameArt::Tastes`.
- Anti-spoiler : un plat ne s'affiche (nom et icône `Food%03d`) que si le bit `GivenFlag` de son `TemporaryId` est levé ; sinon « ????? »
  (mot du jeu, `MiiTouch_FavoriteFoodList_00`), « Aucun » pour une case vide, « Indisponible » sans donnée ou sans catalogue.
- Jauge d'estomac (`MiiTouch_GaugeStomach_00`, `EatFullness`), tenue (nom + icône de la pièce principale, icônes des autres),
  âge (date du jeu et année de naissance). Colonne de droite : portrait, carte Anniversaire / Âge / Humeur, Tenue, Logement (carte 303 × 156).
- Vraie sauvegarde : 0 des 20 plats spéciaux donné (tous « ????? »), 5 plats classés nommés, 11 pièces de tenue nommées, 16 icônes sur 16.
  Estomacs 30/30/0/30/80, âges 25/21/64/34/22. **Pas encore vu sur le Thor.**
- Limites : « Ne vieillit pas » et `DirectAge` non décodés (âge calculé quand même) ; remplissage de l'estomac déduit (voir `ASSETS.md`).

## 2026-12-15 — Vraie carte de l'île (écran par défaut)
- Fini les couleurs de test : sols mesurés à l'exécution sur les icônes `Icon/Floor_*` (méthode de `research/carte.md` §3.3), icônes du jeu
  détourées pour les bâtiments et décorations, maisons à la couleur du type de leur habitant, bulle `Island_HouseMiiFace_00` avec le portrait
  ou la silhouette. Code : `src/island_map.*`, sans Eden ; décodage et dessin sur le fil des images seulement.
- Sur la vraie sauvegarde : 7 sols sur 8 mesurés, identiques au rapport ; `Seaside` sans icône exploitable, hachuré « Couleur du sol indisponible ».
  11 icônes pour 14 sortes d'objets (herbes folles masquées, fontaine sans icône).
- Carte de 1920 × 1280 (16 px par case) ; elle s'ouvre à 1 px d'image par px d'écran sur les maisons (zoom 2,17). Temps sur PC (Release) :
  catalogue 29 ms, icônes 100 ms, dessin 18 ms ; sous AddressSanitizer 0,5 s, 1,5 s et 0,09 s.
- Toucher une maison ou sa bulle ouvre la fiche de l'habitant (`map_tap`, `$tap`) : 5 maisons sur 5 dans le test réel. **Pas encore essayé sur le Thor.**
- Sans décodeur ASTC ou sans catalogue : « CARTE INDISPONIBLE », aucune carte de remplacement.

## 2026-12-15 — Portraits dans le companion (0.4.0, vue sur le Thor)
- Vrais portraits dans la liste, les fiches et les relations, associés à chaque habitant par son nom, gardés entre deux parties (D9).
- Essayé sur PC avec deux captures de la Thor : 5 portraits sur 5, retrouvés par une deuxième session. Couleurs des captures reconverties en sRGB.
- Relu deux fois par des agents : mise à jour d'un visage modifié, rythme des copies, noms proches ou en double, ménage des fichiers, corrigés et testés.
- **Sur le Thor (1.0.4) :** copie acceptée, liste reconnue, 5 portraits sur 5 associés aux bons habitants (mêmes empreintes de fichiers que sur PC),
  5 fichiers écrits dans `persist/010051F0207B2000/portraits`. Le Mii sous la main est pris dès que le curseur bouge. Jeu à 30 images/s liste ouverte.
- Jeu relancé : les 5 portraits reviennent depuis les fichiers, sans rouvrir la liste. Sur l'île : 29,8–30,3 images/s, 50 ms au pire, comme en 0.3.3.
- **Reste à vérifier :** plus de six habitants (deuxième rangée, défilement), mode portable, chapeaux.

## 2026-12-14 — Vague comparée au jeu (0.3.3, vue sur le Thor)
- Face à « Liste des habitants » : jaune, encre et motif identiques, vitesse de 60 images/s, contour à 1 px au pire.
- Argent écrit comme dans le jeu. Bord de vague lissé : 36 petites images choisies par pente et quart de pixel.
- Bord lissé sans surcoût visible : 30 images/s au menu du jeu ([PERFORMANCE](PERFORMANCE.md)). À refaire sur l'île, plus lourde.

## 2026-12-15 — Portraits des Mii : recherche
- **Pas dans la sauvegarde :** les plus gros champs de `Mii`, `Player` et `Map.sav` sont des noms, des dates et des états ; aucun n'est une image.
- Le jeu les dessine lui-même (`Parameter/GfxSnapshotSetting/MiiIcon`) dans un cadre de 256 × 256 (`Common_Mii_00`). Taille et format de la vraie texture : inconnus.
- **Piste 1, à vérifier :** copie de la texture par Eden Duo (`texture_readback`, runtime 24, lecture seule). Conditions remplies sur le Thor. Limites : RGBA8 non compressé, 2 demandes par seconde, et il faudra savoir à quel Mii appartient chaque image.
- **Piste 2 :** redessiner le visage depuis `CharInfoEx` et les modèles du jeu. Long ; le seul exemple trouvé n'a pas de licence, donc lecture seulement.
- **Sonde 0.1 sur le Thor :** la copie de textures fonctionne. Trouvé : visages des Mii sans cheveux ni tête (yeux, sourcils, bouche ; RGBA8, 128 et 384), une nourriture (256), une planche d'affiches (512). Pas de portrait complet, mais 3 des 5 textures de 256 n'ont pas été vues.
- **Piste 3, la plus sûre :** copier l'image finale du jeu (1920 × 1080, sous la limite de 2048) quand la « Liste des habitants » est ouverte, et y découper les portraits. Cases mesurées sur capture : centre x = 230 + 292 × i, y = 301. Il faut ouvrir la liste une fois par partie.
- Le portrait peut être compressé en BC3, comme d'autres textures de visage du jeu selon deux projets de recompilation ; non vérifié pour la liste.
- **Sonde 0.2 sur le Thor : piste 3 validée.** Image finale copiée en RGBA8 sRGB (drapeaux 3), couleurs exactes (fond `#FFC100`, rond `#FFD05A`), liste reconnue, cinq portraits complets découpés (237 × 237).
- Case choisie : rond large de 206–207 px au lieu de 192–193, et la main couvre le bas du portrait. Il faut la reprendre quand le curseur est ailleurs.
- Recherche d'en-têtes de textures en mémoire : rien trouvé (187 Mo lus). Pas de version à fond transparent connue ; piste abandonnée.
- Suite : 0.4.0.

## 2026-12-14 — 0.3.1 vue sur le Thor, 0.3.2 à installer
- Vrai style affiché sur la 1.0.4 : fichiers du jeu ouverts en 0,58 s, 350 textes lus, fiches ouvertes au toucher. 30 images/s tenues.
- 0.3.2 : l'hôte teinte en gris `#E6ECF2` toute image sans `tint` ; blanc déclaré partout, contrôlé à la construction.
- La 0.3.0 se bloquait : l'image qui ouvre les fichiers du jeu était masquée tant qu'ils n'étaient pas ouverts.
- Les tests ne demandent plus que les images visibles d'après le manifeste, comme l'hôte.
- Module relu face au code d'Eden Duo : défauts d'affichage, de cache et de mise à jour corrigés.

## 2026-12-14 — Vrai style du jeu (0.3.0)
- Police, masques, textes et courbes lus dans le jeu du joueur ; le module dessine les images. Paquet sans aucune ressource.
- Comparé à une capture du jeu sur PC : textes et formes à 1 ou 2 px, couleurs conformes.
- Module complet essayé sur PC avec la RomFS de base et une vraie sauvegarde, sous AddressSanitizer.
- **À faire sur le Thor :** installer, vérifier la RomFS 1.0.4, mesurer FPS et temps d'ouverture.
- **Non vérifié :** vague du fond face au jeu, ordre du classement au-delà de deux personnes (« Nº » non affiché),
  couleurs des relations autres que Connaissance et Ami.
- Absents : portraits des Mii (silhouette du jeu à la place), plats préférés, estomac, flèches de tendance.

## 2026-12-14 — RomFS lue, 0.2.0 vue sur le Thor
- 0.2.0 : la fiche s'ouvre au toucher, les données s'affichent. Niveau à partir de 1, problème en cours et relations d’un habitant conformes au jeu.
- RomFS de base inventoriée ; formats d'interface lisibles, sans dictionnaire ni téléchargement.
- Mécanisme réel des contours ondulants et courbes du bouton documentés ([MOTION_DESIGN](MOTION_DESIGN.md)).
- Outil `tools/romfs_inspect.py`. **Pas encore fait :** police, rendu dans le module, comparaison à une capture.

## 2026-12-14 — Fiches habitants (0.2.0)
- Toucher un habitant ouvre sa fiche : niveau, humeur, anniversaire, logement sur la carte, relations.
- Vérifié sur PC avec une vraie sauvegarde. **Affichage et toucher à valider sur le Thor.**
- Non affichés exprès : sujet d'un problème, amour à sens unique, goûts.

## 2026-12-14 — PoC lancé sur le Thor
- Module chargé sur la 1.0.4 ; île, terrain (bon sens) et rafraîchissement après sauvegarde confirmés. Pas de ralentissement ressenti, FPS non mesurés.
- Corrigé en 0.1.1 : liste des habitants décalée, argent affiché en centièmes. **Validé sur le Thor par l'utilisateur.**

## 2026-12-14 — Phase 0 terminée, PoC 0.1.0 prêt
**Fait**
- Audit d'Eden Duo, de ses companions et des projets Tomodachi Life.
- Format de sauvegarde réimplémenté, vérifié sur une vraie sauvegarde.
- Terrain de l'île reconstruit avec ses 173 objets.
- Module arm64 compilé, paquet reproductible, mêmes fichiers que l'outil officiel d'Eden Duo.

**Non vérifié**
- Installation et affichage sur le Thor, performances, build ID du jeu installé.

**Ensuite :** [ROADMAP](ROADMAP.md), « Prochaines tâches ».

**Attendu de l'utilisateur :** essai du PoC ; RomFS exportée ; vidéos de menus ; logo haute définition ([ASSETS](ASSETS.md)).
