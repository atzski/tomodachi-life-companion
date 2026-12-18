# Participer

*Issues in English are welcome. Code comments are in English, the documentation is in French.*

## À ne jamais joindre

Ni dans un ticket, ni dans une proposition, ni dans un commit :

- ROM, firmware, clés, dumps, RomFS, sauvegardes ;
- textures, polices, sons, modèles ou textes extraits du jeu, captures comprises (seule exception : `images/`, la page du projet, D48) ;
- un journal entier : seulement les lignes utiles, relues (noms d'habitants, chemins, adresse).

Décrire avec des mots suffit presque toujours. Un ticket qui contient l'un de ces éléments sera supprimé.

## Le plus utile : essayer sur la console

Le companion n'a tourné que sur une console, avec une seule île. Un retour qui dit « ceci marche » compte autant qu'un bug. À regarder :

1. le logo, puis la carte : combien de secondes avant de voir l'île ;
2. les touchers : ce qui répond mal ou à côté ;
3. les pages qui suivent le jeu : laquelle s'est ouverte, devant quel écran ;
4. la fluidité du jeu avec et sans le companion.

## Proposer du code

1. Ouvrir d'abord un ticket pour tout ce qui change une page ou une règle.
2. Lire [CLAUDE.md](CLAUDE.md) : ce sont les règles du projet, pour les humains aussi. Les principales :
   - lecture seule, ni mémoire du jeu ni sauvegarde ;
   - rien d'inventé : une adresse, un format ou une courbe a une source ou un test ; nos propres choix sont notés « à nous » ;
   - indisponible, zéro et vide sont trois choses différentes ;
   - seulement ce que le joueur a déjà découvert ;
   - le style du jeu, presque pas de texte, aucune icône générique ;
   - `sample` et `tick` ne font que publier : lire, décoder et dessiner se font ailleurs.
3. `python tools/build.py test` doit passer. Le test complet demande une sauvegarde et la RomFS de **votre** jeu, hors du dépôt
   ([TESTING](docs/TESTING.md)) ; dire s'il n'a pas été lancé.
4. Vérifier la licence de tout code repris et l'inscrire dans [REFERENCES](docs/REFERENCES.md). Sans licence, on lit, on ne copie pas.

Toute contribution est publiée sous [GPL-3.0-or-later](LICENSE).
