# Journal des versions

Format [SemVer](https://semver.org/lang/fr/).

## 0.13.6 — 2026-12-18 (pas encore essayée sur la console)
- **Objets en direct** : aliments, vêtements, tenues, trésors, objets et sols du bâtisseur, intérieurs. Un achat se voit en une à deux secondes, sans sauvegarde : pages Objets, Boutique et Bâtir.
- **Constructions en direct** : ce qui est posé, déplacé ou rangé se voit sur la carte, redessinée au plus toutes les trois secondes. Le sol peint attend encore la sauvegarde.
- **Bâtir** : le nombre restant est celui du jeu ; un objet épuisé garde sa place jusqu'à la sauvegarde.
- Corrigé : la 0.13.5 disait ces données introuvables. Elles ne l'étaient pas.

## 0.13.5 — 2026-12-18 (pas encore essayée sur la console)
- **Argent en direct** : la somme du haut de l'écran baisse dès l'achat, sans attendre la sauvegarde. L'adresse est prouvée par dix copies de la mémoire, de trois parties.
- Les objets et la carte restent ceux de la dernière sauvegarde : la sonde ne les a pas trouvés ailleurs.

## 0.13.4 — 2026-12-17 (pas encore essayée sur la console)
- **Bâtir** : après une pose depuis le bas, le compteur de la carte perd un, sans qu'il faille reprendre l'objet. Le jeu n'écrit plus de chiffre une fois l'objet posé (vu sur la console).
- **Vérité** : l'argent, les objets et les bâtiments ne sont **pas** suivis en direct. Le magasin de données du jeu n'est mis à jour qu'en sauvegardant : sur la console, l'argent est passé de 273,10 € à 228,60 € entre deux sauvegardes sans aucun écart avant. Les textes le disent.
- Un changement de carte lu dans le jeu ne passe plus pour une sauvegarde : les pages Bâtir et Boutique ne se vident plus.

## 0.13.3 — 2026-12-17 (essayée sur la console)
- **Bâtiments et maisons** : lus dans le magasin du jeu. Sans effet sur la console : le jeu ne le met à jour qu'en sauvegardant.
- **Portrait d'un nouveau Mii** : une seule image de la liste des habitants suffit ; avant, il fallait y rester plus d'une demi-seconde.
- Une longue pause du jeu ne fait plus oublier que l'on est dans une maison.

## 0.13.2 — 2026-12-17 (essayée sur la console)
- **Traits au-dessus d'un habitant** (D47) : quand le jeu les fait clignoter au-dessus d'un Mii dehors, la carte fait pareil. Le bouton Y les compte.
- **Réglages du Mii en vrai** : la page de création montre chaque réglage de la partie ouverte et de combien de crans il a bougé (« +3 »), lu dans le jeu.

## 0.13.1 — 2026-12-17 (pas encore essayée sur la console)
- **Carte vue à 45°** (D46) : les bâtiments, les arbres et le sol ont les proportions du jeu ; avant, tout était étiré en hauteur. Coins ronds.
- **Plus de cadenas** ; les quatre onglets sont centrés. Plus de bouton de retour sur la page de création de Mii : elle se ferme avec l'éditeur.
- **Dans une maison sans rien tenir** : reconnue aussi, l'habitant n'est plus placé au milieu de la carte.

## 0.13.0 — 2026-12-17 (en cours, pas essayée sur la console)
- **Amours secrètes** (D44) : fiche d'habitant, toile et fiche de paire les montrent avec les mots, le rose et le nuage du jeu.
- **Page Relations** refaite d'après le jeu : fiche de paire à deux flèches, le ressenti écrit dedans ; ressenti sous chaque nom de la toile ; plus de trait sous le nom du milieu ; rien de caché jusqu'à 25 liens.
- **Fiche d'habitant** : les titres « Relations » et des plats ne se superposent plus.
- **Faire un Mii** (D45) : un simple suivi, sans bouton ni photo.
- **Carte** : lumière du soir ; un habitant dont la place est en doute ne gêne plus les autres.

## 0.12.0 — 2026-12-17 (en cours, pas essayée sur la console)
- **Le bas suit le jeu entre deux sauvegardes** (D43) : bulles de la carte et de la fiche, argent, faim et objets possédés sont lus dans le jeu en marche, sans rien y écrire. Si une vérification échoue, la sauvegarde sert comme avant.
  À confirmer sur la console : que le jeu change bien ces données avant de sauvegarder.
- **Carte** : un habitant est reconnu par son nom, plus par un numéro dont le sens n'était pas prouvé. Pendant un changement de scène, une entrée en cours de changement ne fait plus perdre les autres.
- **Outils de création de Mii** (D42), page ouverte par l'éditeur de Mii du jeu : aller d'un toucher à l'une des dix parties du visage.
  - Réglages au doigt (monter, écarter, tourner, agrandir, étirer), maintenus pour répéter. Un chiffre compte les pas ; le toucher revient en arrière d'autant.
  - Couleurs : en toucher une y mène la main du jeu, le joueur valide. « Défaire » quand le jeu le permet.
  - Le visage du début reste affiché ; un doigt dessus montre celui de maintenant.
  - Les 16 personnalités, qui les a déjà sur l'île, et les réglages qui y mènent.
- **Outils de dessin** : la page ne reconnaissait pas le vrai écran du jeu, et ne se serait jamais ouverte. Corrigé d'après un film. Rien n'est plus permis quand un panneau d'options est ouvert.

## 0.11.1 — 2026-12-17 (en cours, pas essayée sur la console)
Retours du joueur sur la 0.11.0.
- **Logo** : il restait un écran jaune. Une de ses images, demandée pendant que la sauvegarde changeait la langue, était refusée, et l'hôte ne la redemandait jamais. Elle est maintenant attendue, et redemandée si elle est refusée. Deux lignes au journal : `TLC logo all-here` et `TLC logo leaves-…`.
- **Aller voir un habitant** : à l'arrivée, la liste du jeu se referme (un seul B, D37). L'écran du haut reste sur lui.
- **Toucher un habitant qui marche** : 48 px autour de lui suffisent, 96 px s'il n'y a rien d'autre sous le doigt ; le plus proche d'abord. Toucher deux fois le même n'arrête plus le trajet, et un second toucher juste après notre B ne l'arrête plus.
- **Entrer dans un bâtiment, en sortir** : la vague du bas se ferme dès que celle du haut est lue, dans la même couleur, et s'ouvre quand le haut montre la suite (D41).
- **« Image indisponible » n'existe plus** : la fontaine, les maisons et les panneaux de travaux ont leur image. Sans rien à montrer, la carte est composée sans image.
- **Carte : les habitants sont où ils sont vraiment en haut**, marchent quand ils marchent et s'arrêtent quand ils s'arrêtent (D40). Leur place est lue dans le jeu en marche, sans rien y écrire.
- Plus aucune promenade inventée. Si le jeu a une autre version, ou si une vérification échoue, chacun reste sur sa maison.
- La bulle de quelqu'un qui est dehors le suit.

## 0.11.0 — 2026-12-17 (non publiée, un premier essai sur la console)
- **Journal de l'île** (D39), page ouverte par un bouton rond de la carte : arrivées, départs, amitiés, couples, ruptures, disputes, déménagements, niveaux, bâtiments et goûts découverts, trouvés en comparant deux sauvegardes.
  Point rouge quand il y a du nouveau. Une ligne mène l'écran du haut à l'habitant, ou montre le bâtiment sur la carte. Il commence vide, à la première sauvegarde lue.
- **Outils de dessin** (D38), page ouverte par l'écran de dessin du jeu : en mode artiste, dix outils et neuf couleurs ; annuler et rétablir dans les deux modes. Le joueur dessine en haut, au doigt ou au stylet.
- Les quatre onglets portent les dessins du jeu au lieu de mots.
- Le logo reste jusqu'à ce que l'île apparaisse en haut ; un toucher le quitte avant.

## 0.10.0 — 2026-12-17 (non publiée, pas essayée sur la console)
- Toucher un habitant sur la carte, ou le bouton rond de sa carte et de sa fiche, amène l'écran du haut sur lui (D37).
- Carte : un bouton va à la bulle suivante ; son chiffre dit combien restent à voir.
- Fiche : toucher l'estomac ouvre les plats du jeu pour cet habitant, le bouton de tenue ses vêtements. Le choix, et l'achat, restent au joueur.
- Fiche de paire : un bouton prend l'autre habitant en main ; au joueur de le poser.
- Construction : la page devient la main du joueur dans l'éditeur du jeu (stock, pavé, tourner, placer, ranger quand le jeu le permet). Elle remplace l'ancien plan. Le bouton de la carte ouvre aussi l'éditeur du jeu.
- Boutiques de nourriture, de vêtements et d'intérieurs : toucher un article y mène le curseur du jeu. La croix seulement, jamais l'achat.

## 0.9.2 — 2026-12-17 (non publiée, essayée sur la console le 17 décembre)
Retours du joueur sur la 0.9.1.
- Une vague change la page : celle que le jeu montre en entrant dans une boutique, à la couleur du lieu, jaune et plus rapide entre les onglets (D35).
- Carte : les habitants ne clignotent plus. L'hôte oubliait leurs images après d'autres pages, et nos demandes lui échappaient. Au retour sur l'île ils
  restent debout un instant, jusqu'à ce que toutes leurs images soient là.
- Langue : quand une sauvegarde arrivait au milieu d'une image, les onglets et le bouton pouvaient nommer une autre langue que le reste pendant une image.
- Construction : la page n'est plus dite prête avant que ses tables soient lues. Elle pouvait se découvrir vide.
- Journal : la ligne `TLC memory` finit par le nombre d'images de figures renvoyées (`sent again`).

## 0.9.1 — 2026-12-16 (non publiée, essayée 13 minutes sur le Thor)
Premiers retours d'un essai de la 0.9.0 sur le Thor.
- Carte : un habitant qui a une bulle est chez lui, comme dans le jeu. Son repère reste sur sa maison, la bulle à côté, et il ne marche pas. Quand la
  bulle finit, il sort devant sa porte. Les autres se promènent, toujours à des places décoratives (D34).
- Toucher un repère ou sa bulle ouvre la même petite carte que toucher un marcheur. La maison elle-même ouvre toujours la fiche entière.
- Logo du départ : il attend la première image du jeu, avant laquelle l'écran du bas reste noir.
- Tenue de départ : elle est de la couleur du type de l'habitant, comme dans le jeu, sur la fiche, aux vêtements et sur la carte. Elle était grise.
- Fiche qui suit : une tenue entière prend la place de quatre pièces au lieu d'un petit carré dans une carte vide.
- Nourriture : quand il n'y a rien à montrer à côté d'un visage, il se met au milieu de sa carte. Rien d'autre n'est dit.

## 0.9.0 — 2026-12-16 (non publiée, essayée 7 minutes sur le Thor)
- Boutiques de nourriture, de vêtements et d'intérieurs : l'écran du bas aide à choisir au lieu de répéter le catalogue. Cartes des habitants
  (estomac et plats aimés, tenue portée, chambre), comptoir d'articles dessous ; toucher l'un interroge l'autre (D27).
- Boutique d'extérieur : ouvre le plan de construction. Trésors et créations : plus de page automatique.
- Catalogue ouvert à la main : nom sous les vêtements et les objets.
- Langues : le companion parle les 13 langues du jeu, celle de la sauvegarde, et en change avec elle, noms des objets compris. Anglais quand
  elle est inconnue. Polices coréenne et chinoises du jeu, dates, âges et coupures de ligne de chaque langue.
  **Nos traductions n'ont pas été relues par des natifs.** Détail : [LOCALIZATION](LOCALIZATION.md).
- Fiche d'habitant : « - » au lieu d'« Indisponible » pour l'anniversaire, l'âge et l'humeur inconnus. Argent caché quand il n'est pas en euros.
- Relations : la pastille « Dispute » ne couvre plus le sentiment écrit dessous ; lien de famille en taille normale quand la place le permet.
- Bulles de pensée du jeu, à ses cinq couleurs, à la place du « ! » : liste, fiche, carte. La couleur seule, jamais le sujet.
  Comme dans le jeu, la bulle respire sans son trait, et deux petits points montent de la tête.
- Fiche qui suit : quand le jeu montre la carte d'un habitant, sa fiche s'ouvre avec ce que le haut ne montre pas (logement, tenue, relations
  à partir de la quatrième), puis la page d'avant revient. Devant un habitant que la sauvegarde ne connaît pas encore, la fiche du précédent se referme.
- News : pendant les news du jeu, leur globe tourne derrière leur logo, dans le décor du studio. Aucun texte de la news, aucun son. Puis la page
  d'avant revient. Page `news` ajoutée : neuf en tout.
- Carte vivante : jusqu'à douze habitants s'y promènent avec leur tenue. Ce n'est pas leur vraie position. Un toucher y mène la carte et ouvre
  une petite carte, d'où l'on va à la fiche entière (D30).
- Carte à la lumière du jeu : matin, après-midi et soir, nuit.
- Onze sons d'interface lus dans le jeu du joueur ; vibration légère à quatre endroits seulement.
- Fiche : anniversaire sur deux lignes quand il est long, trois relations visibles en entier.
- Boutiques, construction, atelier : leurs images sont demandées avant de tourner la page ; plus de page jaune vide.
- Onglets : une seule taille pour les quatre mots ; au repos, le mot seul, posé sur le motif de la barre. Nom trop long dans une liste : coupé par « ... ».

## 0.8.0 — 2026-12-16 (non publiée, vue sur le Thor avec la 0.9.0)
- La page suit le jeu : construction et boutiques s'ouvrent seules, puis la page d'avant revient. Cadenas pour garder une page. Tout s'ouvre aussi à la main.
- Bâtir : plan de l'île à essayer avant de construire (pièces en stock ou découvertes, sols, déplacements, mesures, annuler), gardé d'une partie à l'autre.
- Boutiques : six pages à leurs couleurs, articles découverts, prix, nombre possédé ; offres du jour seulement dans la boutique ouverte.
- Atelier : galerie des créations, qui les porte ou les possède, modèle avec couleurs et quadrillage ; créations dessinées sur la carte.
- Boutiques : bouton « tout » en tête des catégories, premiers articles visibles sous les offres, vêtements agrandis.
- Bâtir : outils de 5 mm, corbeille à part, un bouton pour les sept rayons, un point par case libre autour de la pièce tenue ; plan enregistré à chaque geste.
- Objets : prix sur la fiche, tris par prix ; la catégorie Créations mène à l'atelier.
- Logo animé au départ : le ballon et les lettres du titre du jeu, « Companion » avec sa police. Il cache le chargement de la carte.
- Les boutons qui ne réagissaient pas cèdent sous le doigt : retour, construire, boutique, montrer sur la carte, flèches, tri, carte de la maison.
- Objets : la pastille de tri descend de 4 px ; un message périmé sur les créations est retiré.
- Présentation : README (français, anglais), installation, contribution, modèle de ticket.
- Pour les essais : paquet témoin séparé, qui enregistre l'écran du haut sur l'appareil.

## 0.7.0 — 2026-12-15 (non publiée, pas encore vue sur le Thor)
- Relations, corrigé : après un recentrage, l'ancien graphe restait à l'écran (D18). Les visages glissent vers leur nouvelle place,
  la fiche de paire est compacte et fixe en bas, la toile est centrée sans fiche. Un second toucher rapide n'est plus perdu.
- Île : carte dessinée avec les modèles 3D du jeu (bâtiments, arbres, falaises, routes), après la carte rapide (D19).
- Fiches de lieu, d'objet et d'habitant : ouverture, fermeture et passage à la suivante animés ; voile noir comme le jeu.
- Onglets, catégories et tri : pression visible dès le toucher ; animations à chaque image, sans saut ni répétition.
- Montrer sur la carte : toucher la vignette du logement, ou les jumelles sur la fiche d'un objet posé sur l'île.
- Noms du jeu avec une majuscule ; descriptions masquées à tort rétablies.
- Carte : un toucher juste à côté d'un bâtiment, ou sur son toit, n'est plus perdu.

## 0.6.0 — 2026-12-15 (non publiée, vue sur le Thor : graphe des Relations resté sur l'ancien habitant)
- Quatre onglets : Île, Habitants, Relations, Objets. Page Plus retirée : l'anti-spoiler est toujours actif, sans réglage (D16).
- Île : titre « Île <nom> » tiré du jeu, argent à droite, grande carte (1200 × 800) dessinée avec les textures de sol du jeu,
  mer en dégradé ; liste des habitants et mentions inutiles retirées. Toucher un bâtiment ouvre sa fiche.
- Habitants : tenue en icônes seules ; toucher une pièce affiche son nom (lecture seule, rien ne change dans le jeu).
- Relations : rangées plus larges ; le graphe suit l'habitant choisi (il restait figé) et se dessine environ 3 fois plus vite.
- Objets : toucher un objet ouvre sa fiche (icône, nom, quantité, description du jeu) ; bouton Trier. Ni prix ni numéro d'encyclopédie.
- Changement d'onglet et de catégorie par le fondu `ListSwitch` du jeu (D17).
- Note : l'archive `dist/…-0.5.0.dsmod.zip` a été écrasée par une construction intermédiaire de la 0.6.0 ; la vraie 0.5.0 n'existe plus qu'installée sur le Thor.

## 0.5.0 — 2026-12-15 (non publiée, vue sur le Thor)
- Cinq onglets : Île, Habitants, Relations, Objets, Plus. La carte de l'île, rebâtie depuis la sauvegarde, s'ouvre au départ.
- Fiche complète : plats (seulement ceux déjà donnés), estomac, tenue, âge, logement.
- Page Objets : ce que le joueur a en stock, par catégorie du jeu, avec les icônes et les noms du jeu.
- Page Relations : un habitant au milieu de ses liens, fiche de paire au toucher.

## 0.4.0 — 2026-12-15 (non publiée)
- Vrais portraits des Mii dans la liste, les fiches et les relations. Il suffit d'ouvrir une fois la « Liste des habitants » du jeu.
- Portraits gardés d'une partie à l'autre dans un dossier privé d'Eden Duo, et mis à jour quand la liste est rouverte.
- Fiche : portrait en haut à droite, logement et demandes en dessous.

## 0.3.3 — 2026-12-14 (non publiée)
- Vague du fond : bord lissé et contour calé sur celui du jeu.
- Argent écrit comme dans le jeu (« 106,00 € ») pour un jeu en français et en euros.

## 0.3.2 — 2026-12-14 (non publiée)
- Corrigé : liste, titre, carte et vague affichés légèrement gris.

## 0.3.1 — 2026-12-14 (non publiée)
- Corrigé : la 0.3.0 restait bloquée sur « Ouverture des fichiers du jeu ».
- L'ancien écran reste affiché jusqu'à ce que la nouvelle fiche soit dessinée ; plus de ligne qui clignote au toucher.
- Carte : un glissement sans zoom ne décale plus le zoom suivant.
- Secours sur le jeu de base si une mise à jour renomme ou change un fichier ; le journal nomme le fichier en cause.

## 0.3.0 — 2026-12-14 (non publiée)
- Écrans dessinés avec la police, les formes, les couleurs et les mots du jeu de l'utilisateur, lus à l'exécution.
- Fiche d'habitant : carte du jeu à sa taille réelle, personnalité, jauge, cartes de relation avec le sentiment.
- Vague animée du fond des menus ; bouton « Carte » avec sa vraie animation ; fondu d'entrée de la fiche.
- Le lien social passe avant le lien de famille, comme dans le jeu.
- Demande le runtime 25 (Eden Duo 1.4.1).

## 0.2.0 — 2026-12-14 (non publiée)
- Fiche habitant : niveau et progression, humeur, anniversaire, logement, relations familiales et sociales.
- Pastille sur les habitants qui ont quelque chose à dire.
- Niveau affiché à partir de 1, comme l'indique `ltd-save-editor`.

## 0.1.1 — 2026-12-14 (non publiée)
- Liste des habitants : lignes manquantes et noms coupés corrigés.
- Argent affiché en unités (88.00) et non plus brut.

## 0.1.0 — 2026-12-14 (preuve de concept, non publiée)
- Lecture seule de la sauvegarde : île, argent brut, habitants, satisfaction.
- Vue technique du terrain et des objets placés.
- États distincts : lecture en cours, sauvegarde illisible, module refusé.
