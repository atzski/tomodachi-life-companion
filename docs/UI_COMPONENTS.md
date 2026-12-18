# Composants

Aucun composant final n'existe. Ordre de réalisation proposé en phase 2, chacun comparé à une capture :

| Composant | Utilisé par | Moyen technique |
|---|---|---|
| Panneau à bordure ondulée | Partout | Bandes pré-rendues en boucle |
| Bouton | Partout | Image du module + échelle publiée |
| Barre d'onglets (4) | Partout | Images, transition de page |
| Ligne d'habitant | Habitants, Relations | Liste défilante |
| Badge de notification | Partout | Image + pulsation issue du jeu |
| Repère de carte | Île | Widget `map`, marqueurs dynamiques |
| Case d'objet | Objets | Grille défilante |
| Dialogue | Partout | Page ou calque avec blocage tactile |
| État « indisponible » | Partout, sauf une image | Texte dédié, jamais un zéro. Une image absente ne se dit pas : la carte est composée sans elle |

## États obligatoires
Repos, sélectionné (manette), pressé, désactivé, chargement, vide, indisponible.

## Tenue sur la fiche d'un habitant (0.6.0)
- Icônes des pièces portées seulement : ni le mot « Tenue », ni le nom de la tenue. Le nom d'une pièce vient au toucher (B2, ci-dessous), sans jamais changer la tenue.
- Carte de la fiche : x 607 à 906, y 446 à 570 (coordonnées de la fiche ; + (300, 8) sur le canevas). Position de chaque icône : `OutfitIconRect(n, i)` (`game_art.h`), partagée par le dessin et le toucher.
- Disposition (choix à nous, pas mesurée dans le jeu) : jusqu'à 4 pièces, une rangée centrée, écart 10 px, côté min(88, ⌊(299 − 10(n − 1))/n⌋), soit 88 px jusqu'à 3 pièces, 67 px pour 4 ; 5 ou 6 pièces, deux rangées centrées de 3 au plus, 52 px. Au-delà de 6, les suivantes ne sont pas dessinées.
- Chaque icône est posée sur une case `FactBack` arrondie. Tenue `nullopt` : case vide de 88 px et « Indisponible » en gris. Tenue vide : la carte seule.
- **Bulle du nom d'une pièce (B2)** : `GameArt::PieceBubble`, 319 × 76. Bulle du jeu des cartes de relation
  (`MiiTouch_RelationRanking_00`, `RankTextBase_L^s` / `RankTextBase_R^s`, 68 px de haut), étirée sur la largeur ; le nom du jeu
  (`OutfitLine::name`) au milieu, encre `Ink` à 0,6, resserré au besoin. Nom `nullopt` : « Nom indisponible » en gris.
  Choix à nous : l'emploi de cette bulle (le modèle `Menu_Balloon_00` / `Balloon_MessageS_00` n'a pas été observé), sa largeur,
  la place du mot et ses marges de 24 px.
