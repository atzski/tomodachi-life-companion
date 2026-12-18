# Langues

Le companion parle la langue de la sauvegarde (`Player.LastRegionLanguageID`), parmi les 13 du jeu :
JPja, USen, USes, USfr, EUen, EUes, EUfr, EUde, EUit, EUnl, KRko, CNzh, TWzh. Aucun réglage.

## Quelle langue
- **Anglais (EUen)** quand elle est inconnue : champ absent, code sans archive `Mals/` (EUru, EUpt, USpt), pas encore de sauvegarde.
- JPja est aussi le zéro du champ : dans une partie sans nom d'île ni habitant, il ne veut rien dire, donc anglais (`LanguageOf`).
- Polices de la langue illisibles : tout en anglais, jamais un mot sans ses lettres. Lettre absente de la police : « ? ».

## D'où viennent les mots
| Mots | Source |
|---|---|
| Objets, descriptions, caractères, relations, tris, boutiques | Fichiers de messages du jeu, lus à l'exécution |
| Nos mots | `src/language.cpp` : `French`, `Others`, `Americas` (ce qui change en Amérique) |
| Mots écrits par l'hôte avant le module | `package/labels.json`, mis en petits `.msbt` par `tools/build.py` ; anglais pour les langues hors latin-1 |

- Un mot que le jeu dit aussi prend son terme. `tests/test_lang.inc` compare les deux avec le jeu du joueur (liens, jauge, goûts, catégories).
  En français, les catégories et certains liens gardent nos mots des premières versions.
- **Traductions non relues par des natifs.** Les plus douteuses : les neuf humeurs et leur titre, « Logement », la phrase qui demande
  d'ouvrir la liste, « Fiche » (« Profile »), « Indisponible » en japonais, coréen et chinois, les titres d'onglets (le jeu n'a pas d'onglets).
- Ajouter un mot : une valeur avant `Word::Count`, son français et sa ligne dans `Others`, même ordre (vérifié à la compilation).

## Changement en cours de partie
Le fil de la sauvegarde lit d'abord les polices, les mots et le catalogue, puis remplace tout d'un coup avec la nouvelle photo de la
sauvegarde (`Companion::Speak`), pendant qu'aucune image n'est dessinée. Un échec garde l'ancienne langue, entière. Toute clé d'image avec
des mots porte la langue.

## Écriture
- Polices par écriture (`FontsOf`) : coréen, chinois simplifié et traditionnel ont la leur ; chiffres et latin viennent des mêmes que le reste.
  Taille et hauteur : `fcpx/System_00.bfcpx`. Le sens de la hauteur est déduit : c'est celui qui met le milieu des signes à celui des capitales.
- Lignes : entre deux signes en japonais et en chinois, jamais avant une ponctuation fermante ; après un trait d'union en allemand.
- Dates et âges : ordre et séparateurs du jeu. En français, le mois reste en lettres.
- Argent : montré seulement en euros et en français d'Europe, seul format vérifié. Ailleurs : rien.
- Tri par nom : lecture en kana en japonais ; pas proposé en chinois, dont l'ordre n'est pas connu.
- Place : un mot trop long rétrécit, jamais sous 0,70 dans les largeurs fixes pour nos mots et les liens.
