# Installer

## Ce qu'il faut

| Élément | Version |
|---|---|
| Console | AYN Thor (Android, deux écrans, arm64) : la seule sur laquelle une version du companion a été vue |
| Eden Duo | 1.4.1 ou plus récent (runtime 25) |
| *Tomodachi Life: Living the Dream* | 1.0.4, ou 1.0.0 sans le suivi en direct (pas essayée) ; les autres versions sont refusées ([COMPATIBILITY](COMPATIBILITY.md)) |

Le jeu, les clés et le firmware ne sont pas fournis, et aucune aide n'est donnée pour les obtenir.

> Version d'essai, jouée sur un seul appareil. Le companion n'écrit pas dans la sauvegarde, mais une copie de celle-ci reste une bonne
> habitude avant toute extension.

## Installer

1. Prendre l'archive `.dsmod.zip`, ou la construire avec `python tools/build.py package` (elle arrive dans `dist/`).
2. La copier sur la console, sans la décompresser.
3. Eden Duo : appui long sur le jeu → **Add-ons** → **Install** → **Dual screen mods** → choisir l'archive.
4. Lancer le jeu et entrer dans l'île. Le logo, puis la carte, apparaissent sur l'écran du bas.

Pour une nouvelle version : même chemin. Supprimer l'ancienne archive de la console évite de la choisir par erreur.

## Les premiers pas

- **Une sauvegarde est nécessaire.** Sur une île neuve, le companion attend la première sauvegarde du jeu.
- **Les portraits** viennent de l'image du jeu : ouvrir une fois la « Liste des habitants ».
- **Le logo** reste jusqu'à ce que l'île apparaisse en haut ; un toucher le quitte avant.

## Si quelque chose manque

| On voit | À faire |
|---|---|
| « MODULE NON CHARGE » et une raison | Version du jeu ou d'Eden Duo non prise en charge : voir le tableau ci-dessus |
| « LECTURE DE LA SAUVEGARDE... » qui reste | Entrer dans l'île et laisser le jeu sauvegarder |
| Une page qui reste unie | Attendre quelques secondes ; sinon relancer le jeu, puis le signaler |
| Des données en retard | Normal jusqu'à la prochaine sauvegarde du jeu |

## Signaler un problème

Le journal est dans `Android/data/dev.igawa6.edenduo/files/log/eden_log.txt`. Les lignes utiles contiennent `TLC` ou `DSMod`.
**Le relire avant d'en publier un extrait** : le journal entier contient des chemins de la console. Suite : [CONTRIBUTING](../CONTRIBUTING.md).

## Retirer

Même menu **Add-ons** : désactiver ou supprimer l'extension. Le jeu et la sauvegarde sont intacts.
