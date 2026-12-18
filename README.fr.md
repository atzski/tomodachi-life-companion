# Tomodachi Life Companion

**One island. Two screens.**

*[English version](README.md)*

Un second écran pour *Tomodachi Life: Living the Dream* : pendant que l'île vit en haut, sa carte, ses habitants, leurs
relations et vos objets sont sous vos doigts en bas. C'est un module pour [Eden Duo](https://github.com/igawa6/eden-duo),
pensé pour l'AYN Thor.

> Projet de fans, non officiel, sans lien avec Nintendo. **Aucun contenu du jeu n'est fourni ici** : il faut posséder le
> jeu et l'avoir déjà dans Eden Duo. Le companion lit vos propres fichiers, sur votre appareil.

## Ce qu'il montre

- **Île** : la carte, dessinée avec les modèles du jeu, à la lumière de l'heure. Qui est dehors, et où ; qui est chez lui ; qui a quelque
  chose à dire. Toucher un habitant : le jeu va à lui.
- **Habitants** : leur fiche, leur tenue, leurs goûts déjà découverts.
- **Relations** : qui connaît qui, et ce que chacun ressent, avec les mots du jeu.
- **Objets** : ce que vous possédez, et où le retrouver sur l'île.
- **Construire et boutiques** : la page s'ouvre quand le jeu y entre. Prendre, tourner et poser depuis le bas ; voir qui n'a pas
  encore goûté un plat.
- **Atelier et dessin** : vos créations, et les outils de dessin sous la main pendant que vous dessinez en haut (mode artiste).
- **Création de Mii** : la partie ouverte, de combien de crans chaque réglage a bougé, et les personnalités déjà présentes sur l'île.
- **Journal de l'île** : ce qui a changé d'une sauvegarde à l'autre.

Il parle les 13 langues du jeu (traductions à nous, non relues). Il ne dévoile rien que vous n'ayez déjà découvert, et il n'y a pas
de réglage pour changer cela.

## Ce qu'il ne fait pas

- Il ne modifie ni le jeu, ni sa mémoire, ni votre sauvegarde. Il lit, et appuie sur des touches du jeu quand vous touchez l'écran du bas.
  Jamais pour acheter, vendre ou sauvegarder.
- Il n'envoie rien : le module n'ouvre aucune connexion.
- Il ne suit pas tout en direct. La place des habitants, leurs bulles, votre argent, vos objets et vos constructions suivent le jeu en marche, avec la
  version du jeu essayée seulement. Le sol peint, les fiches, les relations et le journal viennent de **la dernière sauvegarde**.

## Où en est-on

**Version d'essai.** Elle a été jouée sur un seul appareil, un AYN Thor, avec une seule île de sept habitants. La fluidité, la mémoire et la
température n'ont pas été mesurées avec et sans le companion. Détail : [avancement](docs/PROGRESS.md),
[problèmes connus](docs/KNOWN_ISSUES.md), [versions](docs/CHANGELOG.md).

## Installer

Il faut un AYN Thor, Eden Duo 1.4.1 ou plus récent et le jeu en version 1.0.4. La 1.0.0 est acceptée aussi, sans le suivi en direct et sans essai sur la console. Pas à pas : [docs/INSTALL.md](docs/INSTALL.md).

## Construire

```powershell
python tools/build.py all
```

Python 3, le NDK Android et les outils C++ de Visual Studio. Essais : [docs/TESTING.md](docs/TESTING.md).
Fonctionnement : [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Participer

Un essai sur console vaut beaucoup : [CONTRIBUTING.md](CONTRIBUTING.md) dit quoi regarder et quoi ne jamais joindre.

## Licence et sources

[GPL-3.0-or-later](LICENSE). Les en-têtes de `third_party/eden-duo` viennent d'Eden Duo, sous la même licence ; le reste de
`third_party/` garde la sienne. Projets étudiés : [docs/REFERENCES.md](docs/REFERENCES.md).

*Tomodachi Life*, ses personnages et ses images appartiennent à Nintendo.
