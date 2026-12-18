# Tomodachi Life Companion

Companion double écran non officiel pour *Tomodachi Life: Living the Dream* (title ID `010051F0207B2000`),
sur Eden Duo et AYN Thor. Open source, GPL-3.0-or-later. Sans lien avec Nintendo.
Slogans : « One island. Two screens. » / « A whole new way to live the dream. »

Réponses et documentation en français. État courant : `docs/PROGRESS.md`. N'ouvrir que le document utile.

## Commandes

```powershell
python tools/build.py test                  # tests PC, sauvegarde synthétique (MSVC + AddressSanitizer)
python tools/build.py test <dossier> [ppm]  # + une vraie sauvegarde, hors du dépôt
python tools/build.py test <dossier> <ppm> <romfs> <sortie>  # + module complet avec le jeu ; sortie hors du dépôt
python tools/build.py package               # module arm64 + dist/*.dsmod.zip
python tools/build.py temoin                # paquet de test : enregistre des images de l'écran du haut, sur l'appareil
```

Il faut Python 3, le NDK Android (r29 utilisé) et les Build Tools C++ de Visual Studio.

## Structure

- `src/save_container.*` : lecture du conteneur `.sav`. Aucune dépendance à Eden.
- `src/island.*` : modèle de l'île et rendu de débogage. Aucune dépendance à Eden.
- `src/zstd_decode.*`, `src/game_files.*` : formats du jeu (SARC, BNTX, MSBT, polices). Aucune dépendance à Eden.
- `src/byml.*`, `src/catalog.*` : tables du jeu (BYML, RSDB) → noms, icônes, prix, emprises. Aucune dépendance à Eden. Lent.
- `src/island_map.*`, `src/profile.*`, `src/inventory.*`, `src/relations.*` : carte, fiche, objets, relations. Aucune dépendance à Eden.
- `src/places.*` : ce qui est sous un toucher de la carte, montrer sur la carte. Aucune dépendance à Eden.
- `src/bfres.*`, `src/raster.*`, `src/map_scene.*` : carte dessinée avec les modèles du jeu. Aucune dépendance à Eden. Très lent, fil à part.
- `src/motion.h`, `src/transitions.h` : courbes du jeu et animations. Aucune dépendance à Eden.
- `src/page_wave.*` : la vague du jeu qui change la page ; ses widgets sont ajoutés par `tools/build.py`. Aucune dépendance à Eden.
- `src/thoughts.*`, `src/name_match.*`, `src/resident_seen.h` : bulles de pensée, nom lu sur l'image du jeu, qui le jeu montre. Aucune dépendance à Eden.
- `src/live_places.*` : place réelle des habitants, lue dans la mémoire du jeu, vérifiée à chaque étape ; seul endroit des décalages. Aucune dépendance à Eden.
- `src/signs.*` : les traits du jeu au-dessus d'un habitant (D47). Aucune dépendance à Eden.
- `src/live_data.*` : bulles, traits, Mii en création, argent, faim et objets entre deux sauvegardes, lus dans la mémoire du jeu (D43). Aucune dépendance à Eden.
- `src/live_world.*` : ce qui est possédé et construit, lu dans le jeu et mis dans une copie des fichiers de la sauvegarde, tout ou rien. Aucune dépendance à Eden.
- `src/living_map.*`, `src/walkers.*`, `src/figures.*`, `src/skeleton.*` : habitants sur la carte, leurs images. Aucune promenade inventée (D40). `src/daylight.*` : lumière de l'heure. Aucune dépendance à Eden.
- `src/sounds.*`, `src/sound_files.*`, `src/mixer.h`, `src/sound_player.h` : sons du jeu et leur sortie AAudio, sur son propre fil.
- `src/language.*` : tous nos mots, en 13 langues. Aucun mot ailleurs (`tools/build.py` le vérifie).
- `src/game_art.*` : dessine les écrans avec les ressources du jeu. Lent, jamais depuis `sample`.
- `src/canvas.h` : outils de dessin communs aux pages. Aucune dépendance à Eden.
- `src/screen_context.*`, `src/context_nav.h`, `src/doorway.h` : reconnaître l'écran du jeu, choisir la page, suivre l'entrée et la sortie d'un lieu (D41). Purs, aucune dépendance à Eden.
- `src/ask_again.h` : redemander à l'hôte une image qu'il a refusée. Pur.
- `src/tab_icons.*` : les dessins du jeu sur les quatre onglets. Aucune dépendance à Eden.
- `src/page_kit.h` : l'interface des pages à part (`ContextPage`). Aucune dépendance à Eden.
- `src/build_*` (page `batir`), `src/shop_*` (`boutique`), `src/studio_page.*` et `src/creations.*` (`atelier`), `src/news_page.*` (`news`), `src/logo_page.*` (`logo`), `src/draw_page.*` et `src/draw_sight.*` (`dessin`), `src/mii_page.*`, `src/mii_draw.cpp` et `src/mii_sight.*` (`mii`, mot `editor` dans le code).
- `src/journal.*` : ce qui a changé entre deux sauvegardes, et son fichier. `src/journal_page.*` : page `journal`. Aucune dépendance à Eden.
- `src/witness.*` : paquet de test seulement (`tools/build.py temoin`), absent du paquet normal.
- `src/portraits.*` : portraits découpés dans l'image du jeu, et leurs fichiers. Aucune dépendance à Eden.
- `src/pad_driver.*` : touches du jeu enfoncées pour le joueur, étape par étape (D37). `src/mii_list.*` : aller à un habitant par la liste Y du jeu. `src/island_gestures.*`, `src/shop_gestures.*`, `src/brush_gestures.*` (éteint) : les autres gestes. Purs, aucune dépendance à Eden.
- `src/module.cpp` : seul fichier qui parle à Eden Duo (ABI, threads, publication).
- `package/dualscreen/manifest.json` : pages. Le bloc `module` est ajouté par `tools/build.py`.
- `third_party/eden-duo/` : en-têtes ABI copiés tels quels, ne pas modifier.

## Règles permanentes

**Contenu et droit**
- Jamais dans le dépôt ni dans un paquet : ROM, firmware, clés, dumps, sauvegardes, textures, polices, sons,
  modèles ou textes extraits du jeu. Seule exception : `images/`, les captures et le logo de la page GitHub (D48). Les ressources sont lues à l'exécution depuis le jeu de l'utilisateur.
- `Game/` contient le jeu de l'utilisateur : ne pas l'ouvrir, le déchiffrer ni le copier. Ne pas contourner les protections.
- Vérifier la licence avant de réutiliser du code (`docs/REFERENCES.md`). Sans licence = lecture seulement.

**Lecture seule**
- Aucune écriture en mémoire du jeu ni dans la sauvegarde. Aucune modification d'inventaire ou de relations.
- Seule exception, accordée par le joueur le 2026-12-16 et pas encore construite : la position de la caméra du jeu (D36).
- Des appuis sur la manette virtuelle sont permis (D37), seulement par `src/pad_driver.*` et à la suite d'un toucher en bas. Jamais pour acheter, vendre, supprimer, sauvegarder ou répondre à un dialogue.

**Vérité des données**
- Ne pas inventer d'adresse, de format, d'API ni de valeur d'animation. Toute affirmation technique a une source ou un test.
- Une adresse n'entre dans `docs/MEMORY_MAP.md` comme valide qu'avec build ID, méthode et preuve.
- Distinguer : indisponible, zéro, vide. Dans le code : `std::nullopt`, jamais une valeur par défaut.
- Données simulées uniquement dans un aperçu de développement étiqueté.
- Anti-spoiler toujours actif, sans réglage : une donnée lisible n'est pas forcément affichable.

**Interface**
- Direction artistique : uniquement celle de Tomodachi Life. ACNH sert de référence d'ergonomie, pas de style.
- Pas de mode sombre, de thème alternatif, de glassmorphism, d'emoji ni d'icône générique dans l'interface finale.
- Quatre onglets : Île, Habitants, Relations, Objets. Écran par défaut : la carte, après le logo.
- Trois pages sans onglet que le jeu ou le joueur ouvre : `batir`, `boutique`, `atelier` ; trois que seul le jeu ouvre : `news`, `dessin`, `mii` ; une que seul le joueur ouvre : `journal`. L'icône de retour ramène au dernier onglet.
- Une offre de boutique ne se montre que dans la boutique ouverte à l'écran ; un réel daté de la dernière sauvegarde n'est jamais dit certain.
- Pas de bordure en sinusoïde générique : observer le jeu, documenter dans `docs/MOTION_DESIGN.md`.

**Performance**
- `sample` et `tick` tournent à 60 Hz en concurrence avec le jeu : publier seulement. Fichiers, décodage et rendu ailleurs.
- Le snapshot est vidé à chaque tick : tout republier à chaque `sample`.

**Méthode**
- Une phase à la fois (`docs/ROADMAP.md`). Mettre à jour `PROGRESS.md`, et `DECISIONS.md` pour un vrai choix d'architecture.
- Pas de commit, push, publication ni installation sur la console sans demande.
- Deux appareils ADB peuvent être branchés : toujours cibler le Thor avec `-s`.
