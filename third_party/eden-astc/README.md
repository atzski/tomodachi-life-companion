# Décodeur ASTC d'Eden (tests PC seulement)

`astc.cpp` est une copie non modifiée de `src/video_core/textures/astc.cpp` du dépôt
[igawa6/eden-duo](https://github.com/igawa6/eden-duo), commit `959aebbd8b29a27d81148a3a0b14ddd5ee3be0f3`.
Licence GPL-3.0-or-later (Eden), avec des parties Apache-2.0 (FasTC, UNC) : en-têtes SPDX dans le fichier.

`inc/` contient de petites cales écrites pour ce projet (GPL-3.0-or-later) qui remplacent les en-têtes d'Eden
et de Boost dont `astc.cpp` a besoin, pour le compiler seul.

Usage : `tools/build.py test` le compile avec les tests, qui l'appellent avec les mêmes contrôles que
`EdenDsmodHostExtensions::decode_astc` de l'hôte. Il n'entre jamais dans le module ni dans un paquet : sur la
console, le décodage ASTC passe par l'hôte (`src/module.cpp`, `ConfigureBase`).

Pour le mettre à jour : recopier `astc.cpp`, changer ce commit, relancer `python tools/build.py test`.
