# Tests

## Sur PC
```powershell
python tools/build.py all
```
Couvre : hachage, décodage, zéro contre absent, terrain, fichiers tronqués ou corrompus, module complet face à un faux hôte
(pas de sauvegarde, sauvegarde coupée en cours d'écriture, nouvelle version, arrêt). AddressSanitizer est actif.
La sauvegarde de test est synthétique. Une vraie se vérifie depuis un dossier **hors du dépôt** ; seuls des nombres sont affichés.

Avec une vraie sauvegarde, la RomFS et un dossier de sortie hors du dépôt, le test complet ajoute :
- `test_motion.inc` : courbes, numéros d'image, battement ; `HostScreen` rejoue le redessin partiel de l'hôte et retrouve l'ancien
  graphe avec le fondu de la 0.6.0.
- `test_relation_page.inc`, `test_cards.inc` : chaque tick d'un mouvement, double toucher, toucher pendant le trajet, sauvegarde reçue
  fiche ouverte, île changée sous une fiche de paire, hôte en retard. Les `strip_*.txt` et images écrits contiennent des ressources du jeu : hors du dépôt.
- `test_bfres.inc`, `test_raster.inc`, `test_map_scene.inc` : modèles tronqués à chaque octet, triangles sans trou, couleurs des sols à
  12 près, arrêt et nouvelle sauvegarde pendant un dessin.
- `test_names.inc`, `test_taps.inc`, `test_locate.inc` : majuscules et balises ; touchers à côté et sur un toit ; montrer sur la carte.
- 0.8.0 : `test_context.inc` (écrans fabriqués, vraies captures **en sRGB** si `TLC_CAPTURES`, reprise après un écran caché, choix du témoin, modèle des `page_binds`), `test_build.inc`,
  `test_shop.inc`, `test_studio.inc`, `test_logo.inc`.
- `test_tour.inc` : toutes les pages par le vrai module, devant un modèle de la file et du cache de l'hôte : chaque image arrive, aucune page
  ne dépasse le cache, une fiche ouverte ne suit pas dans une autre boutique, l'entrée de `batir` n'a pas de trou.

- 0.9.0 : `test_lang.inc` (13 langues, termes comparés à ceux du jeu, lettres sans dessin), `test_seen.inc` (bulles, lecture du nom, 114 captures sans faux nom, pages ; avec sauvegarde et jeu, `TestLive` : petite carte, fiche suivie, inconnu et main sur le nom, copies perdues, boutique, plan),
  `test_news.inc` (signes du studio et des reportages, page, images qui manquent ou tardent, retour),
  `test_walk.inc` (cases refusées, choix des marcheurs, chez lui ou dehors, toucher d'un repère, visite ; 0.9.1 : couleurs de la tenue de départ avec le jeu, fin d'une bulle en marche dans `TestLive`), `test_light.inc`, `test_sound.inc` (lecture et mixage ; aucune sortie audio sur PC).
- 0.9.2 : `test_wave.inc` (courbes, bords, changements d'avis, doigt posé, écran caché, boutique ouverte par le jeu : aucune page tournée à découvert), `test_walk.inc` (`SecondScreen`, la file et le cache de l'hôte :
  `TestNoBlink` 13 minutes, `TestNoBlinkInAHurry` des boutiques coup sur coup). `tools/build.py` compare au code les couleurs de la vague et le nombre de places des figures.
- 0.11.0 : `test_journal.inc` (paires de sauvegardes fabriquées, fichier abîmé, page), `test_draw.inc` (écran de dessin simulé d'après les mises en page ; `TestWhole`, dans le module entier : aucun A sans surbrillance qui a suivi la croix,
  aucun outil pendant un trait, jamais Plus, Moins ni B ; 1 min 40).

Variables hors Android : `TLC_MINUTE` (minute du jour), `TLC_HEARD` (sons demandés, dans le journal).

Compter environ 30 minutes en 0.8.0 (28 mesurées, machine occupée). Le contrôle « fiche affichée en 2 s » a peu de marge : ne pas lancer deux tests complets à la fois.
Pour aller plus vite sous Windows, sans toucher à `tools/build.py` : variable d'environnement `CL` à `-O2 -bigobj` (AddressSanitizer reste actif ; test rapide en 5 minutes au lieu de plus de 10).

Le test complet attend la sauvegarde de référence du 14 décembre (ses nombres sont dans `test_save_more.inc`) et deux captures de la liste qui montrent ensemble tous ses habitants.
Ses parties sont indépendantes : lancées chacune dans son processus et son dossier, cinq à la fois, elles prennent 17 à 19 minutes avec AddressSanitizer, 3 sans lui. Les limites de temps réel sont multipliées par `Slow` sous AddressSanitizer.

## Sur le Thor
1. Copier l'archive de `dist/` sur la console.
2. Eden Duo : appui long sur le jeu → Add-ons → Install → Dual screen mods.
3. Lancer le jeu, entrer dans l'île.

| Vérification | Attendu |
|---|---|
| Page affichée sur l'écran du bas | Icône du jeu visible |
| Nom de l'île et habitants | Identiques au jeu |
| Argent brut | Le comparer au montant affiché : indique l'unité |
| Terrain | Même orientation que le plan du jeu |
| Pincer, glisser | Zoom fluide |
| Après une sauvegarde du jeu | « Lecture n. » augmente en moins de 10 s |
| Entrer dans deux boutiques de suite, en sortir, changer d'onglet | Une vague chaque fois, à la couleur du lieu, sans saccade ni image qui manque quand elle s'ouvre |
| Relations, objets, une boutique, puis la carte | Les habitants debout un instant, puis en marche, sans clignoter |
| FPS | Voir [PERFORMANCE](PERFORMANCE.md) |

Retrait : même menu, désactiver ou supprimer l'extension. Le paquet ne modifie ni le jeu ni la sauvegarde.

## Paquet témoin
`python tools/build.py temoin` produit `…-<version>-temoin.dsmod.zip`. Il enregistre des images de l'écran du haut (960 x 540, QOI) et un journal texte de chaque changement dans le dossier `temoin` du companion, sur l'appareil seulement : une image n'est gardée que si elle diffère de toutes celles déjà gardées pour le même écran ; 20 par écran suivi, 10 par écran déjà connu, 60 inconnues, 150 par session dont 60 réservées aux boutiques et à la construction, 450 images ou 250 Mo en tout. Un point orange en haut à droite le signale. Les images peuvent montrer des noms. Supprimer le dossier efface tout. Le paquet normal ne contient rien de ce code : `tools/build.py` le vérifie à chaque construction.

Ordre conseillé : paquet témoin d'abord ; chaque boutique, la construction avec et sans objet en main, l'éditeur de maison, l'atelier, l'éditeur de Mii ;
copier le dossier `temoin` ; corriger la table ; puis le paquet normal. Ne jamais publier ces images. La liste est dans [ROADMAP](ROADMAP.md), point 1.

## Journal
`TLC list` et `TLC pad` : le chemin vers un habitant, sans nom ([ARCHITECTURE](ARCHITECTURE.md)).
`TLC context <écran> after <ms> ms` : une ligne par changement d'écran du jeu, sans donnée personnelle.
`Android/data/dev.igawa6.edenduo/files/log/eden_log.txt`. Chercher `DSMod`, `name=main` (build ID) et `TLC save generation` (rythme de sauvegarde),
`TLC map models` et `TLC map drawn` (carte), `TLC memory` (octets gardés, une ligne par minute ; `sent again` : images de figures que l'hôte avait oubliées).
Ne pas publier un journal sans le relire.

## Captures
Les écrans d'Eden sont protégés contre la capture ADB. La documentation d'Eden Duo conseille `scrcpy`, un affichage à la fois.
