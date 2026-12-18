# Feuille de route

| Phase | Contenu | État |
|---|---|---|
| 0 | Découverte et audit technique | Terminée (2026-12-14) |
| 1 | First Working Companion | PoC 0.1.1 validé sur le Thor ; FPS et rythme de sauvegarde à mesurer |
| 2 | Native Visual Identity | Style, polices et textures du jeu lus à l'exécution, vus sur le Thor (0.6.0) |
| 3 | Real Game Data | Sauvegarde : lecture prouvée. Temps réel : recherche |
| 4 | Live Island Map | Carte vue sur le Thor (0.6.0) ; modèles du jeu et « montrer sur la carte » faits en 0.7.0, promenade et lumière en 0.9.0, à voir ; positions des Mii en direct faites en 0.11.1, à voir |
| 5 | Mii Manager | Portraits et fiche complète vus sur le Thor (0.6.0) ; reste le tri des habitants ; favoris et recherche abandonnés (D22) |
| 6 | Smart Inventory | Objets, fiche et tri vus sur le Thor (0.6.0) ; prix et créations faits en 0.8.0, à voir ; reste les idées de cadeaux |
| 7 | Relationship Map | Page vue sur le Thor (0.6.0), refaite en 0.7.0, à voir ; reste le filtre par type de lien (mots à choisir avec l'utilisateur) |
| 8 | Magasins | Page `boutique` faite pour six boutiques en 0.8.0, à voir ; marché exclu. Liste de souhaits abandonnée (D22) |
| 9 | Memories & Daily Life | Agenda, notifications et statistiques abandonnés (D22) ; journal de souvenirs : pas prioritaire, stockage à étudier |
| **10** | **Smart Companion** | **Fait en 0.8.0, à voir** : la page suit le jeu. Quatre boutiques et la construction reconnues sur captures, le reste prédit ; rien d'essayé en marche |
| 11 | v1.0 | Logo, page verrouillable et présentation GitHub faits en 0.8.0, à voir ; reste les FPS comparés avec et sans companion |
| 12 | Advanced | Outil d'aménagement et atelier de création faits en 0.8.0, à voir |

## Prochaines tâches, dans l'ordre
1. **Installer la 0.11.0 sur le Thor** et vérifier d'abord « Aller voir » (0.10.0), puis le journal, les onglets et le logo ; enfin les outils de dessin, par le maquillage d'un Mii ([UI_SCREENS](UI_SCREENS.md)). Puis ce que le premier essai de la 0.9.0 n'a pas montré ou pas mesuré (déjà vu : [PROGRESS](PROGRESS.md)) :
   - fiche qui suit : un habitant de face avec sa carte, deux de suite, un qui parle, une chambre ; le retour à la page d'avant ;
   - bulles : leurs couleurs comparées au jeu, et la fin d'une bulle ;
   - news : moment où la page s'ouvre, globe, retour ; une capture du générique et une du studio de côté ;
   - sons : délai, niveau face au jeu, craquements, casque, dix redémarrages ; vibration agréable ou non ;
   - marcheurs : FPS avec douze figures, décalage sous le doigt, clignotement au retour, toucher et petite carte (ou fiche directe, au choix du joueur) ;
   - lumière : les changements d'heure, et des captures à 6 h, 18 h et 19 h 10 ;
   - langue : durée d'un changement, **seulement sur une copie de la sauvegarde et avec l'accord du joueur** ;
   puis, de la 0.8.0 :
   - logo : temps avant lui et avant l'île, 60 images/s, un toucher le saute ;
   - suivi : chaque boutique, la construction, l'atelier ([TESTING](TESTING.md)) ; retour à la sortie ; rien ne tourne sous un doigt ; le cadenas
     survit à un redémarrage ;
   - FPS du jeu avec une copie de l'image toutes les 0,6 s ; portraits toujours à jour ;
   - bâtir : outils sous le doigt, vieillissement après 30 s, temps d'une carte, glissement, pincement, sens des quarts de tour, plage, plan retrouvé après un redémarrage ;
   - boutiques : offres et prix comparés au jeu, avant et après 5 h, et le lundi ; un achat efface le nombre, la sauvegarde le ramène ;
   - atelier : une vraie création de chaque sorte, son sens et sa taille sur la carte ;
   et, de la 0.7.0 :
   - Relations : le bon graphe après des touchers rapides, recentrage sans saut (film à 60 images/s) ;
   - carte : lignes `TLC map models` (temps, pic) et `TLC map drawn … models 1` (cible 100 ms), FPS du jeu pendant ce premier dessin,
     moment où la carte change, touchers à côté des bâtiments et sur les toits ;
   - fiches : attente de la première fiche d'objet, ouverture et fermeture, flèches rapides ;
   - montrer sur la carte : vignette du logement, jumelles d'un objet posé, plusieurs exemplaires, vue gardée après une sauvegarde ;
   - mémoire : ligne `TLC memory`, une par minute.
   Si le jeu perd des images pendant le dessin des modèles : baisser la priorité ou faire des pauses entre les bandes, avant la qualité.
2. **Liste des habitants à plus de 6, puis 12 habitants** : rangée 2, flèches ZL/ZR, pages ([ASSETS](ASSETS.md)). Aucune capture encore.
3. **Mesurer les FPS et la fréquence de sauvegarde** (lignes `TLC save generation`) : elle décide de l'urgence du point 6.
4. Partager `ProductNumber` et le type de lecteur RomFS dans `game_files`.
5. Points de [KNOWN_ISSUES](KNOWN_ISSUES.md) : plafond de `ShownBonds`, `LBL1` hostile, « aucun lien » dans la fiche de paire.
6. **Chercher le gestionnaire GameData en mémoire** pour obtenir les mêmes champs en direct.

## Pistes pour les portraits
La découpe dans « Liste des habitants » (0.4.0) reste la seule source exacte.
- **Redessiner les Mii** : géométrie lisible dans la RomFS (BFRES `Model/Mii*`, caméra `GfxSnapshotSetting/MiiIcon`), textures de pièces
  dans `MiiParts.bntx`. Bloquants : formules de placement des pièces du visage, dans l'exécutable seulement ; teintes de peau 100 à 113
  introuvables. Estimation : 3 à 6 semaines pour un portrait ressemblant, jamais identique. À ne lancer qu'en cas de besoin réel
  (habitant jamais vu dans la liste), et en l'étiquetant « portrait redessiné ».
- **Autres écrans à copier** (mises en page lues, à observer en jeu) : `Common_DemoInfo_00` (scènes, rond uni, nom dessous),
  classement des relations `MiiTouch_RelationshipsRanking_00` (nom à droite, liste défilante), `Menu_LiveTogetherList_00` (même rond que
  la liste), `Menu_PointChangeList_01`. La liste du bouton Y (`Menu_MiiList_00`) est fréquente mais sur fond à motif, nom seulement au curseur.

## Faisabilité
Détails et preuves : [REVERSE_ENGINEERING](REVERSE_ENGINEERING.md).

### Confirmé par le code, la documentation ou un test
Paquet installable · interface tactile, défilement, zoom, manette, vibrations · réglages persistants (drapeaux) ·
lecture de la sauvegarde en lecture seule · île, argent, habitants, satisfaction · carte du terrain et objets placés ·
relations, historique, boutiques, objets obtenus (à la dernière sauvegarde) · icône réelle du jeu · lecture de la RomFS · batterie et FPS.

### Probable, à tester
Polices, textures, textes et mises en page du jeu décodés à l'exécution · bordures ondulées en boucle de vues pré-rendues ·
rebonds pilotés par le module · données en direct par le gestionnaire GameData · portraits par relecture de texture ·
miniatures des créations (`Ugc/`).

### Incertain, rétro-ingénierie nécessaire
Position des Mii en direct · contexte (menu, dialogue, boutique) · événements et problèmes en direct ·
portraits exacts par reconstruction · aller vers un habitant · actions dans le jeu.

### Non disponible aujourd'hui dans Eden Duo
Sons d'interface (aucune API audio) · appels de fonctions du jeu avec le moteur NCE d'Android · courbes d'animation personnalisées
dans le manifeste · shaders ou géométrie GPU · fichiers écrits par le module (seuls les drapeaux persistent).
