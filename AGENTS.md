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
- `src/thoughts.*`, `src/name_match.*`, `src/resident_seen.h` : bulles de pensée, nom lu sur l'image du jeu, qui le jeu montre. Aucune dépendance à Eden.
- `src/living_map.*`, `src/walkers.*`, `src/figures.*`, `src/skeleton.*` : habitants qui marchent sur la carte, leurs images. `src/daylight.*` : lumière de l'heure. Aucune dépendance à Eden.
- `src/sounds.*`, `src/sound_files.*`, `src/mixer.h`, `src/sound_player.h` : sons du jeu et leur sortie AAudio, sur son propre fil.
- `src/language.*` : tous nos mots, en 13 langues. Aucun mot ailleurs (`tools/build.py` le vérifie).
- `src/game_art.*` : dessine les écrans avec les ressources du jeu. Lent, jamais depuis `sample`.
- `src/portraits.*` : portraits découpés dans l'image du jeu, et leurs fichiers. Aucune dépendance à Eden.
- `src/module.cpp` : seul fichier qui parle à Eden Duo (ABI, threads, publication).
- `package/dualscreen/manifest.json` : pages. Le bloc `module` est ajouté par `tools/build.py`.
- `third_party/eden-duo/` : en-têtes ABI copiés tels quels, ne pas modifier.

## Règles permanentes

**Contenu et droit**
- Jamais dans le dépôt ni dans un paquet : ROM, firmware, clés, dumps, sauvegardes, textures, polices, sons,
  modèles ou textes extraits du jeu. Les ressources sont lues à l'exécution depuis le jeu de l'utilisateur.
- `Game/` contient le jeu de l'utilisateur : ne pas l'ouvrir, le déchiffrer ni le copier. Ne pas contourner les protections.
- Vérifier la licence avant de réutiliser du code (`docs/REFERENCES.md`). Sans licence = lecture seulement.

**Lecture seule**
- Aucune écriture en mémoire du jeu ni dans la sauvegarde. Aucune modification d'inventaire ou de relations.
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
- Quatre onglets : Île, Habitants, Relations, Objets. Écran par défaut : la carte.
- Pas de bordure en sinusoïde générique : observer le jeu, documenter dans `docs/MOTION_DESIGN.md`.

**Performance**
- `sample` et `tick` tournent à 60 Hz en concurrence avec le jeu : publier seulement. Fichiers, décodage et rendu ailleurs.
- Le snapshot est vidé à chaque tick : tout republier à chaque `sample`.

**Méthode**
- Une phase à la fois (`docs/ROADMAP.md`). Mettre à jour `PROGRESS.md`, et `DECISIONS.md` pour un vrai choix d'architecture.
- Pas de commit, push, publication ni installation sur la console sans demande.
- Deux appareils ADB peuvent être branchés : toujours cibler le Thor avec `-s`.
