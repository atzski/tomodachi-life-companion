# Limites et problèmes connus

| Sujet | Effet | Suite |
|---|---|---|
| Sol peint et relations figés à la dernière sauvegarde | Le reste suit le jeu, pour le build `B39FEF373FB12154` seulement | Une sonde avant et après avoir peint |
| Police intégrée d'Eden, avant le module seulement | Accents simplifiés, mots en anglais pour les langues d'Asie | — |
| Pas d'API audio chez l'hôte | Le module ouvre sa propre sortie AAudio (0.9.0) : ouverte sur le Thor sans coupure comptée (16 déc.), pas encore jugée à l'oreille. Si elle ne s'ouvre pas : silence, le reste inchangé | Écouter : délai, niveau, craquements, casque |
| Courbes limitées | Pas de rebond natif | Valeurs calculées par le module |
| Stockage du module | Drapeaux de l'hôte ; portraits dans le dossier du companion | — |
| Mises à jour du jeu | Nouveau build ID, adresses décalées | Sauvegarde peu touchée ; signatures pour la mémoire |
| Sauvegarde hostile : milliers de liens (relations en double) | Pas de lecture hors bornes, mais `ShownBonds` n'est pas plafonné : page Relations très lente à dessiner (fil des images) | Plafonner à la vraie limite d'habitants, une fois sourcée |
| MSBT hostile : `LBL1` avec beaucoup de groupes repartant du même point | Lecture quadratique, lente (pas de débordement) | Borner le total d'entrées lues par la taille du bloc |
| Fiche de paire : un sens sans lien (l'autre en a un) | Mot `Relation/Other` ou « ? » au lieu de « Aucun lien » | Distinguer « pas de lien » de « indisponible » |
| `sample` : 1,1 ms mesuré sur PC (MSVC Debug + AddressSanitizer) | Pas mesuré en Release ni sur le Thor | Mesurer sur le Thor (vague : 620 publications par tick) |
| Prix : centimes, d'après les tables ; jamais comparés à l'écran du jeu | Montrés depuis la 0.8.0, seulement en euros et en français d'Europe | Comparer un objet à la boutique sur le Thor |
| Fiche d'objet : ni idées de cadeaux ni visages (D2) | `ItemCard` reçoit une liste vide | Brancher quand des goûts découverts (`GivenFlag`) existent sur une sauvegarde |
| Descriptions d'objets avec une balise de substitution | Masquées sur la fiche (elle remplace un mot) ; les balises muettes ne masquent plus rien | Décoder les balises de substitution |
| Hôte (eden-duo `959aebb`) : `partial` ignore `full_owed` (`mod_redraw.cpp`) | Avec `src_fade_ms`, l'ancienne image est dessinée opaque, puis seul ce qui change (la vague) est redessiné : elle reste. Cause du graphe de la 0.6.0, modélisée par un test ; seulement probable pour celui de la 0.5.0 | `src_fade_ms` et `src_fade_bind` refusés par `tools/build.py`. À proposer à Eden Duo : ajouter `&& !full_owed` à la condition |
| Carte en modèles sur le Thor (16 déc.) : 3,4 s après la carte rapide, pic 88,6 Mo, jeu « fluide » pour le joueur | Le pic est compté par le code, pas par le système ; aucun FPS relevé | Relever le FPS |
| Carte rapide, pendant ces 3 à 4 s | Mer nettement plus sombre que celle des modèles et du jeu | Accorder les deux couleurs, capture à l'appui |
| Carte en modèles : ce qui manque | Ni bouées ni rochers en mer (position non prouvée, introuvable dans la sauvegarde), ni décor de maison (règle inconnue), ni personnages, ni nacelles de la grande roue (attache non lue) ; `GridUVRotate` non appliqué | Dessiner quand la règle est prouvée |
| Carte en modèles : couleur des maisons | Le lien entre `Hilight_NN` et la ligne NN est déduit ; il concorde avec cinq maisons vues à l'écran. Personnalité inconnue ou maison partagée par deux types : gris | Comparer d'autres personnalités |
| Carte en modèles : hauteurs de plage et de mer déduites, lumière réglée sur une capture | Autre heure ou autre météo : couleurs différentes du jeu | Comparer sur le Thor |
| Carte : un toucher sur un toit qui couvre l'emprise d'un autre objet | L'objet de l'emprise s'ouvre, pas celui du toit (l'emprise exacte passe d'abord) | Voir si cela gêne à l'usage |
| Carte en modèles : après une sauvegarde qui déplace un objet | L'ancienne carte reste, et refuse les touchers, jusqu'à la fin du nouveau dessin | Mesurer sur le Thor ; au-delà d'environ 3 s, montrer la carte rapide |
| Carte en modèles : écume plus fine et plus pâle que dans le jeu, image un peu plus claire | Réglée sur une seule capture | Comparer au zoom 3 sur le Thor |
| Fermeture du jeu pendant le dessin des modèles | L'hôte attend la fin de l'étape en cours (un sol, une distance, un modèle ou une bande) | Mesurer sur le Thor |
| Cache d'images de l'hôte (64 Mio) : il oublie sans prévenir | Fiches et vignettes protégées par une époque dans leur clé ; un graphe des Relations vu longtemps avant peut encore apparaître d'un coup | Ajouter l'époque aux graphes si on le voit |
| Remplacement de la carte rapide par celle des modèles | Instantané, sans fondu (aucun fondu sûr chez l'hôte) | — |
| Boutique aux trésors | « Nom indisponible » : son nom contient la balise (5, 1), sans doute le nom du joueur, non prouvé | Une capture de son enseigne dans le jeu |
| Fiche d'objet : le voile tombe au toucher, la fiche attend son image | Écran sombre un instant ; non mesuré sur le Thor | Si c'est visible, lancer le voile avec la fiche, comme pour un lieu |
| Relations au-delà de 25 liens | La fiche recouvre des visages | — |
| Relations, 18 à 25 liens | Les traits du second anneau passent sous les visages et les noms du premier | — |
| Amour secret : fiche de la personne aimée, amour mutuel, amour et dispute | Dessinés d'après les fichiers du jeu, jamais vus dans le jeu | Une capture de chacun |
| Fiche de paire quand le jeu ne permet pas la rencontre | La place du bouton reste vide, à droite | — |
| Catégories touchées toutes les 4 images environ | L'icône allumée suit avec retard ; vu seulement à la vitesse des tests | — |
| File d'images de l'hôte : un seul fil, aucune annulation (ARCHITECTURE.md) | Après la page Objets, le premier graphe des Relations attend les images d'objets déjà demandées ; le recentrage attend, 3 s au plus | Visages, fiches et graphes voisins préchargés, fond du graphe en cache, clés du snapshot précédent servies. Mesurer sur le Thor (`TLC image graph`) ; proposer une annulation à Eden Duo |
| Carte : `RoomInvalid` n'a ni texture ni icône ; `UGC` non plus quand le dessin est illisible | Cases hachurées, sans légende | Observer une création du joueur dans le jeu |
| Carte : masques de bord posés sur la grille décalée d'une demi-case | Probable (formes cohérentes), code du jeu non lu | Comparer les bords herbe/béton et route/béton à l'écran du haut |
| Carte : mer, murs et écume mesurés sur une seule capture | Couleurs d'un seul éclairage ; image de 15,4 Mo dans le cache de 64 Mio de l'hôte | Comparer sur le Thor ; surveiller les purges (`module image refused`) |
| Fiche d'un bâtiment : sens du quart de tour de l'emprise non prouvé (`RotY` 90 et 270) | Pour 90 et 270, le toucher prend les cases des deux quarts de tour ; `RotY` inconnu, les quatre (choix à nous : une case de trop plutôt qu'un toucher manqué). Le haut d'un bâtiment ne répond qu'avec la carte en modèles | Comparer sur le Thor un bâtiment non carré tourné de 90° |
| Fiche d'un bâtiment pendant la lecture du catalogue | Le toucher hors des maisons ne fait rien tant que le catalogue n'est pas lu, ou si le fil des images le tient à cet instant (`try_lock`, jamais d'attente dans `sample`) | Toucher de nouveau |
| Valeurs « probables » non prouvées | Papier des objets à un texel par pixel ; sens du remplissage de l'estomac | Comparer à une capture du jeu |
| Écrans reconnus en marche le 16 déc. : île, fiche, quatre boutiques. **D'après les mises en page seulement :** boutique des créations, rachat, deux entrées et atelier | La page peut ne pas s'ouvrir seule, ou mal. Elle s'ouvre toujours à la main | Paquet témoin, puis corriger la table de `src/screen_context.cpp` |
| Copie de l'image du jeu toutes les 0,6 s en permanence | 8 Mo copiés sur le fil du tick ; aucune saccade signalée au premier essai | Mesurer ; sinon `LookPace` (`src/context_nav.h`) |
| Bâtir : base de la dernière sauvegarde | Ce qui a été construit depuis n'y est pas ; orange et voile pâlissent, bords pointillés, après 30 s | Marquer les cases prises |
| Bâtir : sens du quart de tour déduit, plage et unicité des magasins non essayées, niveaux d'île 2 à 4 jamais dessinés | Une place montrée peut être refusée par le jeu | Comparer dans l'éditeur |
| 0.10.0 : lecture du nom en encre dans la liste | Juste sur un film 720p agrandi et sur des images fabriquées ; jamais sur une copie en pleine taille. Un nom non lu : arrêt, jamais A | Lire `TLC list` dans le journal |
| 0.10.0 : plus de 6 habitants, ordre de la liste changé à la main, noms identiques | Pages et ordre non filmés ; chaque case est relue, donc plus lent, pas faux. Même nom : pas de bouton | Essai avec plus de 6 habitants |
| 0.10.0 : éteint | Second habitant d'une rencontre, photo (ZR), pinceau | Filmer la liste avec un habitant en main, ZR maintenu, la croix dans les outils du pinceau |
| 0.10.0 : curseur d'une boutique | Croix au bord de la grille et durée de la bulle non filmées. Autre catégorie affichée : rien n'est enfoncé | Essai, journal `TLC pad shop` |
| Écran de dessin : croix le long de la barre, Y puis couleurs, annuler et rétablir allumés jamais filmés | L'écran est reconnu sur un film (0.12.0). Un geste qui ne se vérifie pas s'arrête avant A. Un trait n'est vu qu'à la copie suivante (environ une demi-seconde) | Filmer ces gestes ; une image du mode simple avec ses outils |
| Hôte 1.4.2 : une image refusée n'est redemandée que si elle est repeinte | Une image arrivée ne repeint que les widgets qui la montrent. Sans repeinte forcée, la page attend pour toujours (logo de la 0.11.0) | Contourné : `src/ask_again.h` repeint après 2, 4, 6 et 8 s, 5 refus au plus. À signaler à Eden Duo |
| 0.11.1 : vague d'entrée lue avec 0,6 s de retard au pire | Deux copies par seconde au plus : c'est la limite de l'hôte. Une vague du jeu plus courte que ça peut n'être jamais lue : la page tourne alors comme avant | `TLC door: nothing came` dit une entrée abandonnée ; juger sur le Thor |
| 0.11.1 : objets faits par le joueur, posés sur l'île | Leur image vient du modèle et de la création. Jamais vu : aucun sur l'île d'essai | Une sauvegarde qui en a |
| 0.11.0 : journal vide au départ | Il ne raconte que ce qui change entre deux sauvegardes lues | Sauvegarder deux fois dans le jeu |
| Bâtir, aperçu : ombres des choses retirées, bords carrés du sol reconstitué | Défaut visible de près | — |
| Bâtir ouvert dans la première seconde après le lancement | Fond et icône de retour seuls jusqu'à la première carte, 12 s au plus ; ensuite les images manquantes paraîtraient une à une | Mesurer |
| Boutique : créations jamais vues sur une vraie partie ; style de la semaine lu dans une seule sauvegarde | Papier seul, ou mauvais style | Comparer |
| Atelier : aucune création réelle lue ; sens et taille sur la carte non prouvés (`Size`, `Scale` ignorés) ; usage des plats créés non montré | Tout est éprouvé sur des surfaces fabriquées | Une vraie création de chaque sorte |
| Aide au choix : vue sur le Thor avec six habitants seulement. 2, 15 et 70 habitants et longs noms essayés sur des copies | Taille des doigts, lecture des petites cartes | Voir sur la console |
| Aide au choix : un long nom est rétréci sous 26 px : un seul mot de plus de neuf à douze lettres (4 à 6, et plus de 15 habitants), plus de quinze lettres environ (7 à 15) | Peu lisible | Vrais noms longs |
| Aide au choix : maisons partagées, chambre de chacun non prouvée (`RoomIndex`) | Visage seul, sans coche | Décorer une chambre d'une maison partagée, puis relire la sauvegarde |
| Aide au choix : sauvegarde de plus d'une heure, estomacs cachés | Les plats aimés restent | Voir si le jeu sauvegarde assez souvent |
| Boutique : plus de 1500 articles | La fin de la liste manquerait ; le jeu a 1434 vêtements et tenues, compté par un test. Objets garde sa limite de 500 | — |
| « Style hebdo » et « T&C Reno » peu contrastés | Couleurs et texture du jeu, gardées | — |
| Page d'un onglet ouverte la première fois | Les vignettes d'Objets paraissent une à une, comme en 0.7.0 ; seules les pages sans onglet attendent leurs images | Étendre `AwaitKit` si cela gêne |

| Fiche qui suit, vue en marche pour un seul habitant | La page tourne environ 1 s après l'ouverture de la carte, et revient environ 1 s après le retour de l'île | D'autres visites |
| Fiche qui suit : habitant absent de la dernière sauvegarde | Personne n'est nommé, la page ne tourne pas ; ouverte sur un autre, elle se referme en 1 à 2 s si le nom est net et les deux ronds du bas visibles ; sinon elle attend le retour de l'île, 30 s au plus | — |
| Fiche qui suit : habitant créé depuis la dernière sauvegarde, dont le nom ne diffère d'un autre que par I et l | Pris pour l'autre | — |
| News : jamais vues en marche ; studio de côté et vue à -50 d'après les fichiers | La page peut s'ouvrir un peu tard | Captures d'une émission entière |
| News : le générique n'est pas reconnu | La page s'ouvre au studio, pas au générique | Une capture du générique |
| News : 30,7 Mio dans le cache de 64 Mio de l'hôte | Après les news, des images d'autres pages peuvent être redemandées | Mesurer sur le Thor |
| News : continents dessinés en cases de 3 px, adoucis | Légère trame visible de près | Voir sur le Thor |
| Tenue de départ : couleurs des types lues sur les images, vues dans le jeu pour un seul | Un autre type pourrait avoir une couleur voisine de la sienne | Comparer un habitant d'un autre type |
| Bulles bleue et rouge foncé jamais vues dans le jeu | Couleur peut-être échangée | Comparer, puis corriger `thoughts.cpp` |
| Toucher une figure n'amène pas l'écran du haut sur elle | Demandé par le joueur ; la caméra du jeu n'a pas été trouvée | Une lecture en direct d'abord |
| 0.11.1 : places en direct prouvées sur une seule partie de 6 habitants, build `B39FEF373FB12154` | Après une mise à jour du jeu, ou si la mémoire est rangée autrement : tout le monde sur sa maison, immobile, et la raison dans le journal (`TLC live`) | Essai sur le Thor ; refaire la sonde pour un autre build |
| 0.12.0 : bulles, argent, faim et objets lus dans le jeu en marche : fraîcheur **pas prouvée** | Si le jeu ne change ces données qu'en sauvegardant, une bulle arrive encore en retard, comme avant | La ligne `TLC data` du journal, pendant qu'une bulle apparaît en haut |
| 0.12.0 : relations laissées à la dernière sauvegarde | Une amitié nouvelle ne se voit qu'après la sauvegarde | Savoir si le jeu change le lien avant sa scène (spoiler) |
| 0.12.0 : deux places d'un habitant se séparent par moments, cause non prouvée | Il reste à sa dernière place, 2 s au plus, puis son repère revient chez lui ; les autres ne bougent pas | L'écart donné par la ligne `TLC live` (« apart by ») |
| 0.12.0 : notre nombre de bulles est plus petit que la pastille Y du jeu | Le jeu compte aussi les habitants aux traits jaunes (accident, invitation, mini-jeu), absents de la sauvegarde | Une copie de la mémoire pendant qu'un habitant a ces traits |
| 0.12.0 : le jeu montre l'intérieur d'une maison | Tout le monde a son repère chez soi, même ceux restés dehors ; personne n'est montré en visite. Signe vu sur une seule capture : dans une pièce très claire, il peut être manqué | La ligne `TLC live` « in a house », et des captures d'autres pièces |
| 0.11.1 : plus de 12 habitants dehors | Les suivants gardent le repère de leur maison | Dessiner plus de figures si le coût le permet |
| Départ, et carte qui change de lumière | Coupe franche, sans fondu enchaîné : il faudrait `src_fade_ms`, qui redessine mal chez l'hôte (plus haut) | Quand l'hôte sera corrigé |
| Image d'une figure refusée cinq fois par l'hôte | Cette troupe n'entre pas : les repères restent jusqu'à la suivante. Jamais vu, lu dans le code | — |
| Relations | Garde son propre dernier habitant, pas celui de la page Habitants (choix à nous) | À demander au joueur |
| Figures : suivent la carte avec un tick de retard sous le doigt | Léger décalage pendant le glissement | Juger sur le Thor ; sinon les effacer pendant le geste |
| Figures : l'hôte peut oublier leurs images (cache de 64 Mio) | Au retour sur l'île elles restent debout jusqu'à ce que tout soit revenu : 0,9 s au pire pour 6 habitants sur PC, 1,9 s pour 12 | Juger sur le Thor ; `sent again` dans le journal |
| Figures : plus de 255 images avec leurs bulles (7 habitants ou plus) | Gardées en deux parts, pas toutes à la fois : un trou reste possible en changeant de page très vite. Essayé seulement sur un modèle | Le module entier avec 12 habitants |
| Vague : l'hôte repeint presque tout l'écran du bas à chaque image | Fluidité et coût inconnus sur le Thor | Mesurer ; si c'est lourd, raccourcir d'abord celle des onglets |
| Vague : doigt posé, ou premières secondes du jeu | La page change sans elle ; l'ancien fondu au début | — |
| Vague : rayon plein d'une boutique (40 articles ou plus) | Elle s'ouvre après 0,4 s, avant les derniers articles ; la liste entre ensuite d'elle-même | Juger sur le Thor |
| Lumière : quatre moments seulement, réglés sur quatre captures ; passage d'un coup | 6 h plus claire que dans le jeu ; de 17 h à 19 h, la couleur de 18 h 28 ; mer du large sans les reflets sombres des nuages | Captures à 6 h, 17 h 15, 18 h 50, et un autre soir |
| Départ la nuit | La carte rapide est en plein jour jusqu'à celle des modèles | — |
| Changement de langue : 1 à 4 s sur PC, pas mesuré sur le Thor | L'ancienne langue reste entière pendant ce temps | Mesurer |
| Traductions à nous, jamais relues par des natifs | Mots maladroits possibles | [LOCALIZATION](LOCALIZATION.md) |
| Traits au-dessus d'un habitant : seulement pour qui est dehors | Le signe que le jeu pose sur une maison ne se voit pas en bas ; la pastille de Y peut être plus petite | Trouver ce qui pose le signe sur la maison |
| 0.13.3 : bâtiments suivis entre deux sauvegardes | Si le jeu ne tient ses données à jour qu’en sauvegardant, la carte attend comme avant | Poser un objet, puis lire `map N` dans `TLC data` |

## Pièges rencontrés
- Dans une région défilante, le `rect` d'un widget est en coordonnées du **canevas**. `tools/build.py` le vérifie.
- La police intégrée n'a que `A-Z 0-9 : - . / % + ,`. `tools/build.py` le vérifie.
- Dans l'archive, le module va sous `dualscreen/modules/`. À la racine, l'installateur refuse le paquet.
- L'en-tête du SDK utilise un attribut GNU : `tests/msvc_compat.h` le neutralise pour MSVC.
