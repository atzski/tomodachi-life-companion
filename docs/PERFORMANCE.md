# Performance

## Objectif
Animations du companion à 60 FPS sans perte mesurable pour le jeu.

## Mesures disponibles
| Mesure | Valeur | Contexte |
|---|---|---|
| Décodage des 3 fichiers + rendu du terrain | 20 ms | PC, compilation de test avec AddressSanitizer |
| Ouverture de la RomFS privée | 33 ms | Thor, companion Wonder |
| Fondu de page | 17 vues en 268 ms, 4,3 ms en moyenne, 19,8 ms au pire | Thor, companion Wonder |

| Ouverture des fichiers du jeu et table de la vague (0.3.0) | environ 0,2 s | PC, optimisé |
| Dessin d'une fiche | environ 30 ms, hors du jeu | PC, optimisé |
| `sample` complet | 0,5 ms | PC, **sans** optimisation, AddressSanitizer |
| Place des habitants (0.11.1) : une lecture | 25 petites lectures, 6,3 Ko pour 4 dehors ; 5 lectures et 0,7 Ko de plus par habitant ; environ 4 µs sur une copie de la mémoire | PC, optimisé, sans l'hôte ; 15 fois par seconde, hors du tick. **Sur le Thor : à lire dans `TLC live`** |
| Référence : second écran fixe (0.3.0 bloquée) | 30 images/s, 50 ms au pire, 176 % de CPU | Thor, carte de l'île, 3 × 2 s |
| Vague animée, fiche ouverte (0.3.1) | 30 images/s, 50 ms au pire, 139 % de CPU au total, dont environ 7 % pour `DSModRedraw` | Thor, carte de l'île, 3 × 2 s ; autre cadrage, CPU non comparable |
| Vague à bord lissé, carte affichée (0.3.3) | 30 images/s, 50 ms au pire ; `DSModRedraw` 6,4 % d'un cœur | Thor, menu « Liste des habitants », 9 × 2 s ; à refaire sur l'île |
| Portraits, sur l'île, une copie toutes les 2 s (0.4.0) | 29,8–30,3 images/s, 50 ms au pire | Thor, île, 3 × 2 s |
| Portraits, liste ouverte, une copie toutes les 0,6 s (0.4.0) | 29,8–30,0 images/s, 50 ms au pire | Thor, « Liste des habitants », 3 × 2 s |
| Dessin d'un graphe des Relations ; carte redessinée (0.6.0) | 7 à 46 ms ; 88 à 105 ms | Thor, journal |
| Copie de l'image du jeu, 1920 × 1080 (sonde 0.2) | 0,4–0,6 ms côté module ; jeu à 30 images/s, 50 ms au pire | Thor, « Liste des habitants », environ une copie toutes les 3 s, 9 × 2 s |
| Ouverture des fichiers du jeu (0.3.3) | 678 ms | Thor |
| Ouverture des fichiers du jeu (0.3.1) | 578 ms | Thor |

Mesures courtes : le protocole ci-dessous reste à suivre.

## Protocole
Même lieu, même durée (3 min), température stable, trois passages :
companion désactivé → activé immobile → activé en faisant glisser la carte.
Relever FPS moyen, 1 % le plus bas, température. Seuil d'alerte : 2 % de FPS en moins.

## Règles
- Rien de bloquant dans `sample`. Lecture des fichiers sur un thread de basse priorité.
- Ne pas animer ce qui est caché : le module s'arrête avec l'écran secondaire (`module_tick_hidden: false`).
- Limiter la surface animée : moins de 60 % du canevas et 4 zones, sinon tout est repeint.

## Carte en modèles (0.7.0, PC seulement)
Un fil, `/O2`, vraie île, 4 échantillons par pixel : 1,05 à 1,42 s en tout (chargement 0,49 à 0,85 s, lumière environ 0,09 s, dessin
environ 0,48 s) ; pic compté par le code 75,7 Mo ; bulles posées sur la carte finie en 3 ms. Limites fixées : 1,5 s et 80 Mo.
Sur le Thor : à mesurer (estimation de départ : 2,5 à 5 s, sur un fil de basse priorité).

## Changement d'onglet (0.6.0, à mesurer)
- Avant : fondu de page de l'hôte. Les deux pages sont dessinées sur le fil du tick avant le départ, ce qui mange la durée, puis la page d'arrivée est redessinée presque à chaque image, car la vague change toutes les 2 images (`mod_pages.cpp:282-366`, `430-447`).
- Maintenant : `"transition": "none"`, et le contenu s'efface puis revient par `tint_bind` (`ui.fx`, voir [MOTION_DESIGN](MOTION_DESIGN.md)). Rien n'est dessiné sur le fil du tick ; la vague est figée pendant les 10 images.
- Avec la vague (D35) : 48 bords, 9,2 Mo, plus 1,3 Mo par motif vu ; 100 ms de dessin au départ sur PC, hors du tick ; 21 à 37 Mo d'images gardées selon la page (10 à 25 avant), sur les 64 du cache de l'hôte. Tick au pire 0,64 ms sur PC. L'hôte repeint presque tout l'écran à chaque image de la vague : **coût sur le Thor inconnu**.
- Figures gardées en usage (0.9.2) : `sample` sur la carte 0,35 ms en moyenne sur PC en changeant de page sans arrêt ; l'hôte parcourt jusqu'à 256 petits widgets de plus pendant qu'une page arrive, 80 sinon. Pas mesuré sur le Thor.
- La surface touchée (Relations, grille d'Objets) dépasse 60 % du canevas : chaque image est un redessin complet, sur le fil de rendu.
- À relever sur le Thor :
  - les lignes « DSMod transition » avant (0.5.0) et après ;
  - 60 publications par seconde pendant le changement ;
  - le temps de « page-draw » par image, comparé à 16,7 ms ;
  - aucune image du jeu perdue, avec le protocole ci-dessus.
