# Carte mémoire

**Trois chaînes vérifiées**, pour un seul build : la place des habitants dehors, le magasin de données du jeu, et tous les habitants de la partie. Le reste du companion lit la sauvegarde.

## Règle d'entrée
Une ligne n'est ajoutée comme valide qu'avec tous ces éléments :

| Nom | Build ID | Adresse ou signature | Type | Méthode de découverte | Preuve | Date |
|---|---|---|---|---|---|---|
| Habitants dehors : place, sens, identité | `B39FEF373FB12154` seulement | `[main+5232D58]`, chaîne ci-dessous | Objets du jeu | Copies de la mémoire faites par une sonde qui ne fait que lire, étudiées hors ligne | Voir « Preuves » | 2026-12-17 |
| Magasin : tout champ des trois fichiers, par le hash de son nom | `B39FEF373FB12154` seulement | `[main+5239A90]`, « Les données du jeu en marche » | Objets du jeu | Les mêmes copies | 5 021 des 5 022 champs présents ; tous ceux comparés (environ 4 900) égaux à la sauvegarde | 2026-12-17 |
| Tous les habitants, dehors ou non : bulle, faim | `B39FEF373FB12154` seulement | `[main+386BF80]`, même section | Objets du jeu | Les mêmes copies | 6 habitants sur 6, trois copies | 2026-12-17 |

## Habitants dehors (validé pour `B39FEF373FB12154`)
Constantes : `src/live_places.h` (`B39F`), nulle part ailleurs. Nombres en hexadécimal. Autre build ID : rien n'est lu.

| Étape | Où | Vérifié à chaque lecture |
|---|---|---|
| Gestionnaire R | `[main+5232D58]` | classe `main+3249368` |
| Liste B | `[R+E0]` | capacité `600` ; entrées à `[B+8]` |
| Entrée, `30` octets | `[B+8] + 30·i` | classe `main+3244BB8` ; `+10` : en usage `main+32478A8`, vide `main+3072AE0` (la première vide finit la liste) ; `+18` : nœud N |
| Nœud N | | classe `main+3245620` |
| Place O | `[N+28]` | `[O] = O+8`, classe en `O+8` `main+3245E08` ; x, y, z en `O+50` ; numéro de l'habitant (u32) en `O+2C28` |
| Nom | objet en `N−D6318` | classe `main+30863E8`, pointeur sur son propre texte, capacité `20` ; UTF-16 en `N−D6304`, égal au nom d'un habitant de la sauvegarde, et d'un seul |
| Sens | `[N+F8]` | classe `main+3245718` ; matrice 3×4 par lignes en `+E0` : place en 4e colonne, sens en 3e ; droite, et à moins d'une case de `O+50` |

**Pas un compteur ni une liste chaînée** : un tableau rempli depuis le début. Un mot de chaque entrée change d'une copie à l'autre : le jeu semble le remplir sans cesse. Aucun nombre d'entrées n'est identifié.

**Monde → carte** : centre de la case (x, y) en (−118 + 2x, −78 + 2y). Sur notre image, où ce centre est à +0,5 : `(X + 118) / 2 + 0,5` et `(Z + 78 − Y) / 2 + 0,5`.

**Preuves.** Trois copies d'une même partie (6 habitants), prises en 75 s.
- 25 pointeurs, classes et noms justes pour les quatre de la liste, dans les trois copies. Numéro en `O+2C28` égal à la place dans la sauvegarde pour les six : **cela ne prouve pas que c'en est une** (voir « Identité »).
- Les deux absents de la liste sont les deux seuls à avoir une bulle dans la sauvegarde du même moment, donc chez eux ; leur place y vaut 0, 0, 0.
- Le nom n'est relié au nœud par aucun pointeur trouvé, mais par une distance fixe. Elle est prouvée autrement : une seconde matrice, dans le bloc du nom, a la même place et le même sens ; rien n'existe avant
  le premier ni après le dernier ; un décalage d'un habitant contredirait les bulles.
- Origine : 163 des 175 objets posés tombent juste ; l'origine voisine la moins mauvaise, 97.
- Suivi de 97 s, 4 lectures par seconde, rejoué par le code du module : 328 moments, aucune lecture refusée, marche à 0,7 case par seconde. Aucun point dans l'eau ni dans un bâtiment : rues, herbe, place de la fontaine, pied de deux arbres.

**Limites.** Une seule partie, une seule île, 6 habitants. **Pas vu :** une autre session, plus d'habitants, un habitant qui entre ou sort, la liste hors de l'île, la marche sur le sable (hauteur), le jeu quand il
ajoute un habitant. « Absent de la liste » veut dire « pas dehors » : chez lui d'après les bulles ; dans un autre bâtiment, on ne le distingue pas.

**Identité (corrigé en 0.12.0, prouvé sur la console le 2026-12-17).** Le numéro en `O+2C28` n'est **pas** la place dans la sauvegarde. Le journal donne, pour trois habitants sur six, numéro/place 1/0, 2/1 et 0/2 ;
le nom, lui, est juste. C'était la cause du refus de la 0.11.1 (« a name is not the one of the save ») : les copies ne pouvaient pas le montrer, numéro et place y étaient la même suite 0 à 5. Avec la 0.12.0 : état « right », 3 dehors sur 6.
Depuis, **le nom désigne l'habitant** quand un seul de la sauvegarde le porte et qu'un seul nœud le porte ; le numéro ne sert qu'entre deux noms égaux. Le journal dit, sans nom, le numéro lu, la place du nom dans la sauvegarde, les longueurs et le nombre de lettres pareilles.

**Deux places qui se séparent (console, 33,4 à 35,0 s, au premier affichage de l'île).** Les deux places comparées sont `O+50` et la matrice de `[N+F8]`. Pour un habitant, elles diffèrent de plus d'une unité deux lectures sur trois, pendant 1,6 s.
Dans les copies elles sont égales à 0,05 unité près, en marche aussi : une marche n'explique donc pas l'écart. **Cause non prouvée.** Le journal compte maintenant ces lectures et donne le plus grand écart. Cet habitant seul est inconnu, 2 s au plus ; les autres ne changent pas.

**Chez soi.** Pour les deux absents de la liste, dans les trois copies, `O+50` vaut 0, 0, 0 et la matrice une place près de l'origine (1,4 ; 2,7 et 1,1 ; 2,6) : sans doute celle de la pièce. Rien de trouvé ne dit dans **quelle** maison quelqu'un se trouve : aucune visite n'est affichée.

**Le jeu montre une pièce.** Une capture : un habitant est dans la pièce à l'écran, et notre carte le montre encore dehors, loin de cette maison. La liste n'est donc pas crue pendant ce temps (`InHouse`, `src/screen_context.*`). Ce qu'elle contient alors n'a pas été lu : le journal le dira (« in a house »).

## Les données du jeu en marche (validé pour `B39FEF373FB12154`)
Constantes : `src/live_data.h` (`Data_B39F`), nulle part ailleurs. Nombres en hexadécimal. Autre build ID : rien n'est lu.

### Le magasin
| Étape | Où | Vérifié à chaque lecture |
|---|---|---|
| Magasin G | `[main+5239A90]` | classe `main+3265398` |
| Table du type t (`FieldType`, 0 à 32) | `G + 8 + 60·t` | classe `main+32653B8 + A0·t` ; nombre n en `+8` (u32), répété en `+20`, et 2n en `+24` |
| Index | `[table+18]`, 2n mots de 8 octets | Murmur3 du nom (bas), rang (haut) ; place de départ `hash mod 2n`, puis la suivante |
| Valeur | `[table+10] + pas·rang` | classe du type, ci-dessous |

| Type | Pas | Classe `main+` | Valeur |
|---|---|---|---|
| Bool / Int / Float / UInt | 18 / 20 / 20 / 20 | 3266880 / 3266940 / 3266A00 / 3267000 | `+15` (octet) / `+18` |
| Enum / UInt64 | 30 / 28 | 3266AC0 / 3267180 | `+18` / `+20` |
| Tableaux Bool, Int, Float, UInt, UInt64 | 30 | 32668D8, 3266998, 3266A58, 3267058, 32671D8 | nombre (u64) puis pointeur en `+20` |
| Tableau Enum | 40 | 3266B18 | de même |
| Tableau de textes (32) | 78 | 32673A8 | de même en `+68` ; éléments de 50 : pointeur sur son propre texte, capacité 20, UTF-16 en `+C` |

Le seul champ absent est un champ de `Map.sav` de type 32, sans usage chez nous.

**Le magasin suit la sauvegarde, pas le jeu** (console, 2026-12-17) : l'argent n'y change qu'au moment de sauvegarder. L'argent dépensé se lit ailleurs, ci-dessous.

### L'argent du joueur, dès l'achat (validé pour `B39FEF373FB12154`)
| Étape | Où | Vérifié à chaque lecture |
|---|---|---|
| Porteur | `[[main+522D320] + 2B0]` | adresse dans le tas |
| Objet O | `[porteur + 348]` | classe `main+31D1288` |
| Argent | `O+38` (u32, centimes) | le même nombre en `O+3C` |

Méthode : la valeur de la sauvegarde cherchée dans la copie `a1` de la sonde 4, puis les pointeurs remontés jusqu'au programme. Preuve : dix copies de trois parties différentes donnent la chaîne et la bonne somme, quel que soit le placement du programme (sonde 2 : 20440 ×2 ; sonde 3 : 27310 ×2 ; sonde 4 : 22860, 22760 après un achat de 1 €, puis 17760 après un achat de 50 €, 17760). La sauvegarde suivante dit 22760, comme la copie : le magasin, lui, disait encore 22860. Lu seulement quand le magasin est celui de la sauvegarde chargée (`live::MoneyOf`).

### Les objets et les constructions, dès l'achat et dès la pose (validé pour `B39FEF373FB12154`)
Constantes : `src/live_world.h` (`World_B39F`). Décalages depuis l'objet P, classe `main+319EEC8`, en `[[main+390F1A0] + 88]` (le premier de classe `main+31A0720`).

| Rayon | Où | Classe | Fiche | Pas | Places |
|---|---|---|---|---|---|
| Aliments | `P+F70` | `main+319F158` | `main+31A09C0` | 48 | 512 |
| Objets du bâtisseur | `P+13000` | `main+319F1C0` | `main+31A0A40` | 50 | 512 |
| Sols | `P+27090` | `main+319F228` | `main+31A0AC0` | 48 | 50 |
| Trésors | `P+21CDE0` | `main+319F360` | `main+31A0B00` | 40 | 300 |
| Intérieurs | `P+22A500` | `main+319F430` | `main+31A0A80` | 50 | 512 |
| Vêtements, tenues | `P+28D48`, `P+19FD98` | | `main+31A09C0` | 28 | fiches seules, dans l'ordre de la sauvegarde |

- En-tête d'un rayon : classe, racine, fin des nœuds, premier nœud, nombre et places (u32). C'est un arbre dont les nœuds se suivent en mémoire : il se lit d'un bloc. Nœud : clé en `+18` (Murmur3 du nom), fiche en `+20`.
- Fiche : dernière obtention en `+8` (u64), nombre en `+10`, nouveau en `+14`, état en `+18` (0 à 4 : `Lock`, `New`, `Arrived`, `Opened`, `Obtained`).
- **Constructions** : après le tas des habitants (plus bas), deux tas voisins de même forme, lien en `+60`, nom en `+20` : `MapObject` (texte `main+30981D5`) et `MapObjectLarge` (`main+30981E0`). Un enfant par élément. Sa partie de classe `main+3081BD0` est entre `+660` et `+698`, ou en `+12A0` (créations) :
  clé en `+30`, **en main** en `+3E`, date de pose en `+140` (zéro : élément fixe du jeu, pas posé), rotation en `+200`. La case (x, y) suit la classe `main+3071630`, entre `+300` et `+498`. Numéro de maison : case `+1518`, pour la clé `EF367ADA`.

Méthode : états connus de la sauvegarde cherchés dans les copies, puis pointeurs remontés jusqu'au programme. Preuve : le code du module, rejoué sur les 18 copies des sondes 2 à 5 (cinq lancements du jeu, deux îles de 175 et 187 constructions), redonne `Player.sav` et
`Map.sav` **à l'octet près**. Seuls écarts, ceux qui ont été faits devant la sonde : un aliment 1, 2, 3, 4 ; un objet 5, 8 (achat), 7, 6 (deux poses) ; 187, 188, 189 constructions. Un objet en main n'est pas compté posé, et son nombre baisse à la pose.

**Pas prouvé** : le sol peint. Des grilles semblables existent, mais aucune copie n'en montre une qui change : il reste celui de la dernière sauvegarde. Ce que les deux tas contiennent quand le jeu montre une pièce n'a pas été lu : la carte garde alors la dernière vue juste.

Une liste d'achats existe aussi (classe `main+3183FE0`) ; ce n'est pas un inventaire. **Non utilisée.**

### Les habitants
`[main+386BF80]` (classe `main+3097D68`) ; `[+28] + 20` : un tas du jeu (classe `main+321A940`), dont la liste des enfants est en `+40` (nombre en `+50`, place du lien `58` en `+54`).
Un enfant par habitant : classe `main+321A3A8`, père en `+8`, lien en `+58`. Son nœud N est en `+11C0F8` : le même que plus haut, nom compris.

| Donnée | Où | Vérifié |
|---|---|---|
| Ce qu'il a à dire | `N+FC50` : identifiant en `+8` (u32), fin en `+78` (u64) | classes `main+3092710` en `N+FC20`, `main+30711F8` en `N+FC50` |
| Faim (`EatFullness`) | `N−D9E78`, valeur en `+8` | classe `main+3085FB8` ; 0 à 100 |

**Les deux tableaux de la première recherche.** Celui de `tas+37AC7F64` est dans le tampon du fichier : l'image de `Mii.sav`, recouverte au début par celles de `Player.sav` et `Map.sav`. C'est la dernière écriture, rien de plus.
Celui de `tas+36A2D880` est dans le magasin.

**Ce qui n'est pas prouvé : la fraîcheur.** Les trois copies ont été faites 111 à 185 s après une sauvegarde, et rien n'y diffère d'elle : ni un champ du magasin, ni une donnée d'un habitant. Elles ne disent donc pas si le magasin change entre deux
sauvegardes, ni lequel des deux change le premier. Supposé : la donnée de l'habitant est celle dont le jeu se sert. Le module lit les deux ; la ligne `TLC data` du journal compte les écarts de chacun avec la sauvegarde.

**Fraîcheur des soucis, tranchée sur la console (0.13.2).** Pendant environ 90 s, deux écarts chez l'habitant et aucun dans le magasin ; le magasin les a eus à 191,04 s, la sauvegarde à 191,30 s. Pour eux, l'habitant change d'abord.

**Carte (0.13.3).** Les champs `MapObject.*`, `MapGrid.GridX.GridZ.FloorKeyHash` et `Mii.Location.HouseMapId` se lisent dans le magasin, vérifiés sur deux copies. `RotY` est un tableau de flottants : type 5, classe `main+3266A58`, pas de `30`, valeur en `20`.

**Console, 2026-12-17 (0.12.0).** Magasin et habitants lus justes, 6 sur 6, 17,5 ms au pire, sur le fil de la sauvegarde (jamais `sample` ni `tick`). Aucun écart avec la sauvegarde en 170 s. **Cela ne tranche pas la fraîcheur** : d'une sauvegarde à l'autre, seule une
fin d'humeur a changé dans `Mii.sav`. Il n'y avait donc rien à voir.

### Les signes au-dessus d'un habitant (validé pour `B39FEF373FB12154`)
En `N+70F18`, l'objet qui joue les effets de cet habitant (classe `main+32332F0`). En `+28`, la tête de la liste des effets en cours ; en `+38`, leur nombre (u32), puis la place du lien (`10`).
Pour chaque lien p : l'objet est en `p−10` (classe `main+3233008`) ; `[p+20]` est sa ligne dans la table du jeu (alignée sur 4 octets seulement), et `[ligne]` son nom, en ASCII, fini par zéro.

| Nom | Dessin de `Common_MiiAttention_00` | État |
|---|---|---|
| `BVIconAIMiniGame` | `MiniGame`, trois traits verts | **prouvé** : présent sur la copie où ils clignotaient, absent 6 s plus tard et sur 7 autres copies |
| `BVIconAccident` | `Accident`, quatre traits violets | par son nom, jamais vu |
| `BVIconTalk` | `Invitation`, quatre traits jaunes | **déduit** : trois noms, trois dessins, les deux autres pareils. Une ligne `signs 0/0/1` du journal le prouvera |

Le jeu ne joue pas l'effet pour quelqu'un qui est chez lui : le signe posé sur une maison n'est pas lu ainsi, et la pastille de Y du jeu peut compter plus que la nôtre.

### Le Mii en cours de création (validé pour `B39FEF373FB12154`)
`[main+38A34A0]` = X, nul partout ailleurs que dans l'éditeur (trois copies dedans, cinq dehors). Autour : classe `main+3178E10` en `X−D8`, `main+3178C10` en `X+188`.
En `X+2C`, les 152 octets de `CharInfoEx`. **Prouvé** : la hauteur des sourcils (octet 122) a valu 10, puis 7 après trois crans vers le haut, puis 8 après un vers le bas. Les autres places viennent de la bibliothèque citée dans [REFERENCES](REFERENCES.md), pas d'un essai.

Méthode pour les deux : cinq copies de la mémoire faites par un paquet de test (3 dans l'éditeur, 2 sur l'île), puis relues par le code du module.

Préférer une signature de code à une adresse fixe. Build ID inconnu : fonction désactivée, jamais approximée.

## À trouver
| Cible | Priorité | Apporte |
|---|---|---|
| Objets possédés et carte de maintenant | 1 | Compteurs de Bâtir et de la boutique avant la sauvegarde (le magasin ne change qu'en sauvegardant) |
| État du jeu (menu, dialogue, zone) | 2 | Companion contextuel |
| Textures des visages | 4 | Portraits |

`TomodachiLTDStructs` publie des positions de fonctions, mais **sans préciser la version du jeu** : elles orientent une recherche, rien de plus.
