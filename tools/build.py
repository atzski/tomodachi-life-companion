#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile, teste et empaquette le companion. Aucune dépendance hors NDK, Visual Studio et Python.

    python tools/build.py test [dossier_sauvegarde] [terrain.ppm]   tests sur le PC
    python tools/build.py package                                   module Android + .dsmod.zip
    python tools/build.py temoin                                    paquet de test qui enregistre des images
    python tools/build.py all                                       les deux

NDK : variable ANDROID_NDK_HOME, sinon le plus récent de <SDK Android>/ndk.
"""
from __future__ import annotations

import copy
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = Path(os.environ.get("TLC_BUILD", ROOT / "build"))  # TLC_BUILD : dossier de travail séparé
DIST = ROOT / "dist"
TITLE = "010051F0207B2000"
VERSION = "0.13.6"
PLATFORM = "android-arm64-v8a"
# Tout src/*.cpp, sauf le témoin (package temoin), qui n'entre jamais dans un paquet normal.
WITNESS = ROOT / "src/witness.cpp"
SOURCES = [p for p in sorted((ROOT / "src").glob("*.cpp")) if p != WITNESS]
EXPORTS = {"eden_dsmod_get_module", "eden_dsmod_get_extensions", "eden_dsmod_get_save_extensions",
           "eden_dsmod_get_texture_extensions"}
# Seuls ces types de fichiers peuvent entrer dans un paquet : aucune ressource du jeu.
PACKAGE_SUFFIXES = {".json", ".so", ".msbt"}  # .msbt : les nôtres (write_msbt), jamais ceux du jeu


def fail(message: str) -> None:
    raise SystemExit(f"erreur : {message}")


def run(*args: object, **kw) -> str:
    result = subprocess.run([str(a) for a in args], capture_output=True, text=True, encoding="utf-8",
                            errors="replace", **kw)
    if result.returncode:
        fail(f"{Path(str(args[0])).name} a échoué\n{result.stdout}{result.stderr}")
    return result.stdout


def ndk_bin() -> Path:
    if home := os.environ.get("ANDROID_NDK_HOME"):
        ndk = Path(home)
    else:
        sdks = [os.environ.get("ANDROID_HOME"), Path.home() / "Android/Sdk",
                Path(os.environ.get("LOCALAPPDATA", "")) / "Android/Sdk"]
        found = [n for s in sdks if s for n in Path(s).glob("ndk/*") if n.is_dir()]
        if not found:
            fail("NDK Android introuvable (définir ANDROID_NDK_HOME)")
        ndk = max(found, key=lambda p: [int(x) for x in re.findall(r"\d+", p.name)])
    hosts = list(ndk.glob("toolchains/llvm/prebuilt/*/bin"))
    if not hosts:
        fail(f"NDK incomplet : {ndk}")
    return hosts[0]


def build_ids() -> list[str]:
    """Une seule source de vérité : la table Builds de module.cpp."""
    text = (ROOT / "src/module.cpp").read_text(encoding="utf-8")
    table = re.search(r"std::array Builds\{([^}]*)\}", text)
    ids = re.findall(r'"([0-9A-F]{16})"', table.group(1)) if table else []
    if not ids:
        fail("aucun build ID dans src/module.cpp")
    return ids


def msvc_environment() -> dict[str, str]:
    vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    where = run(vswhere, "-latest", "-products", "*", "-property", "installationPath").strip()
    script = Path(where) / "VC/Auxiliary/Build/vcvars64.bat"
    if not script.is_file():
        fail("outils C++ de Visual Studio introuvables")
    result = subprocess.run(f'"{script}" >nul && set', shell=True, capture_output=True, text=True,
                            errors="replace", check=True)
    return dict(line.split("=", 1) for line in result.stdout.splitlines() if "=" in line)


def test(args: list[str]) -> None:
    BUILD.mkdir(exist_ok=True)
    exe = BUILD / ("tlc_tests.exe" if os.name == "nt" else "tlc_tests")
    include_dirs = [ROOT / "src", ROOT / "third_party/eden-duo", ROOT / "third_party/stb",
                    ROOT / "third_party/eden-astc", ROOT / "third_party/eden-astc/inc"]
    # Décodeur ASTC d'Eden, pour les tests seulement : sur la console, l'hôte le fournit (decode_astc).
    inputs = [*SOURCES, *sorted((ROOT / "third_party/eden-astc").glob("*.cpp")), ROOT / "tests/test_main.cpp"]
    if os.name == "nt":
        env = msvc_environment()
        cl = Path(env["VCToolsInstallDir"]) / "bin/Hostx64/x64/cl.exe"
        objects = BUILD / "tests"
        objects.mkdir(exist_ok=True)
        # L'en-tête du SDK marque ses exports avec __attribute__, inconnu de MSVC et inutile ici.
        run(cl, "/nologo", "/std:c++20", "/utf-8", "/bigobj", "/EHsc", "/W4", "/Zi", "/MD", "/fsanitize=address",
            f"/FI{ROOT / 'tests/msvc_compat.h'}", "/D_CRT_SECURE_NO_WARNINGS", *(f"/I{d}" for d in include_dirs),
            *inputs, f"/Fo{objects}\\", f"/Fd{objects / 'tests.pdb'}", f"/Fe{exe}", env=env)
    else:
        env = dict(os.environ)
        run("clang++", "-std=c++20", "-g", "-O1", "-Wall", "-Wextra", "-fsanitize=address,undefined",
            "-pthread", *(f"-I{d}" for d in include_dirs), *inputs, "-o", exe)
    manifest = json.loads((ROOT / "package/dualscreen/manifest.json").read_text("utf-8"))
    check_manifest(manifest)
    print(f"vague (page_wave.h) : {inject_wave(manifest)} widgets")
    write_layout(manifest)
    for lang, words in read_labels().items():  # relus par les tests
        (BUILD / f"labels_{lang}.msbt").write_bytes(write_msbt(words))
    print(f"fondu du contenu (fx.<page>) : {inject_fx(manifest)} images, manifeste de {manifest_size(manifest)} octets")
    check_tints(manifest)
    # Les images de chaque page, pour que les tests ne demandent que celles que l'hôte demanderait
    # sur la page affichée.
    page = BUILD / "page_images.txt"
    lines = []
    for p in manifest["pages"]:
        for w in p["widgets"]:  # « %d » pris dans « bind » : écrit @nom, que les tests remplacent par la valeur
            if w["type"] != "image":
                continue
            if "src_format" in w:
                w["src"] = w["src_format"].replace("%d", "@" + w["bind"])
            lines.append("|".join([p["id"], *(str(w.get(k, "" if k != "repeat" else 1)) for k in
                                              ("src", "src_bind", "need_bind", "repeat", "repeat_bind"))]) + "\n")
    page.write_text("".join(lines), "utf-8")
    result = subprocess.run([str(exe), str(page), *args], env=env)
    if result.returncode:
        fail("tests en échec")


WITNESS_WORD = b"TLC witness"  # dans chaque message de src/witness.cpp


def compile_module(witness: bool = False) -> Path:
    out = BUILD / (PLATFORM + ("-temoin" if witness else ""))
    out.mkdir(parents=True, exist_ok=True)
    library = out / f"{TITLE}.so"
    tools = ndk_bin()
    suffix = ".exe" if os.name == "nt" else ""
    run(tools / f"clang++{suffix}", "--target=aarch64-linux-android24", "-std=c++20", "-O2", "-fPIC",
        "-shared", "-Wall", "-Wextra", "-fvisibility=hidden", "-fvisibility-inlines-hidden",
        "-ffunction-sections", "-fdata-sections", f"-ffile-prefix-map={ROOT}=.",
        "-static-libstdc++", "-I", ROOT / "src", "-I", ROOT / "third_party/eden-duo",
        "-I", ROOT / "third_party/stb", *(["-DTLC_WITNESS", WITNESS] if witness else []), *SOURCES,
        "-Wl,--no-undefined", "-Wl,--gc-sections", "-Wl,--exclude-libs,ALL", "-Wl,-s",
        "-Wl,-z,max-page-size=16384", f"-Wl,--version-script={ROOT / 'src/exports.map'}",
        f"-Wl,-soname,{TITLE}.so", "-o", library)
    symbols = run(tools / f"llvm-nm{suffix}", "-D", "--defined-only", library)
    exported = {line.split()[-1] for line in symbols.splitlines() if line.split()}
    if exported != EXPORTS:
        fail(f"symboles exportés inattendus : {sorted(exported)}")
    if (WITNESS_WORD in library.read_bytes()) != witness:
        fail("le témoin est dans le module normal, ou absent du module de test")
    return library


def check_glyphs(manifest: dict) -> None:
    """La police intégrée d'Eden n'a que ces caractères ; les autres disparaissent à l'écran.
    Les mots accentués (« Île ») sont dessinés par le module, avec la police du jeu ; ceux de package/labels.json le
    sont sans leur accent (mod_ui_text.cpp, FallbackCodepoint)."""
    texts = [s.get("label", "") for s in manifest.get("settings", [])]
    for page in manifest["pages"]:
        texts.append(page.get("title", ""))
        for w in page["widgets"]:
            texts += [w.get("text", ""), *w.get("text_map", {}).values()]
    for text in texts:
        if bad := re.sub(r"[A-Z0-9 :\-./%+,]", "", text):
            fail(f"caractères absents de la police intégrée : {bad!r} dans {text!r}")


# [LANG] Les mots que l'hôte écrit avant que le module dessine (package/labels.json).
LABELS = ROOT / "package/labels.json"


def read_labels() -> dict[str, dict[str, str]]:
    return json.loads(LABELS.read_text("utf-8"))


def write_msbt(words: dict[str, str]) -> bytes:
    """Un fichier de messages au format que l'hôte lit (mod_msbt.cpp) : LBL1 (une seule case) et TXT2, en UTF-16."""
    labels, texts, at = b"", [], 4 + 4 * len(words)
    offsets = []
    for i, (label, text) in enumerate(words.items()):
        name = label.encode("ascii")
        labels += bytes([len(name)]) + name + struct.pack("<I", i)
        texts.append((text + "\0").encode("utf-16-le"))
        offsets.append(at)
        at += len(texts[-1])
    out = b""
    for magic, body in ((b"LBL1", struct.pack("<III", 1, len(words), 12) + labels),
                        (b"TXT2", struct.pack(f"<I{len(offsets)}I", len(offsets), *offsets) + b"".join(texts))):
        out += magic + struct.pack("<I8x", len(body)) + body + b"\xab" * (-len(body) % 16)
    return b"MsgStdBn" + struct.pack("<HHBBHHI10x", 0xFEFF, 0, 1, 3, 2, 0, 32 + len(out)) + out


def check_labels(manifest: dict) -> None:
    """Chaque mot de l'hôte existe dans chaque langue, tient dans la page et s'écrit avec sa police (latin-1) ;
    « text », celui des hôtes sans msbt, est l'anglais."""
    words = read_labels()
    keys = set(words["en"])
    if any(set(w) != keys for w in words.values()) or manifest["msbt"] != {"own": "file:text/{LANG}.msbt"} \
            or manifest["msbt_lang_fallback"] != ["own", "en"] \
            or {v[1] for v in manifest["msbt_lang"].values()} != set(words):
        fail("package/labels.json : un mot ou une langue manque")
    used = set()
    for page in manifest["pages"]:
        for w in page["widgets"]:
            if "text" not in w:
                continue
            key = w.get("text_src", "").removeprefix("msbt:own#")
            used.add(key)
            if words["en"].get(key) != w["text"]:
                fail(f"page {page['id']} : {w['text']!r} n'est pas le mot anglais de {w.get('text_src')!r}")
            room = 184 if key.startswith("tab.") else 1200
            for lang, said in ((lang, own[key]) for lang, own in words.items()):
                if len(said) * 4 * w["text_scale"] > room or any(ord(c) > 0xFF for c in said):  # 4 px par lettre
                    fail(f"{lang}, {key} : {said!r} trop long, ou hors de la police de l'hôte")
    if used != keys:
        fail(f"mots de l'hôte inutiles : {keys - used}")


def check_tints(manifest: dict) -> None:
    """Sans teinte, l'hôte multiplie l'image par sa couleur de texte, #E6ECF2 : elle paraît grise."""
    for page in manifest["pages"]:
        for w in page["widgets"]:
            if w["type"] == "image" and not {"tint", "tint_bind"} & w.keys():
                fail(f"image sans tint : {w.get('src') or w.get('src_bind')}")


# Fondu du contenu au changement d'onglet (ListSwitch du jeu, src/transitions.h). Restent nets :
# l'en-tête, le titre, la barre des catégories d'objets et leur papier (P_Bg_00, hors du groupe
# N_ListInOut_00 de Menu_Item_00).
# Chaque page a son opacité (fx.<page>, src/module.cpp) : une page que l'hôte vient de tourner est
# invisible tant que le module ne l'a pas vue à l'écran.
FX_PAGE = "fx."
PAGES = ["logo", "ile", "habitants", "relations", "objets", "batir", "boutique", "atelier", "news", "journal", "dessin", "mii"]
TABS = PAGES[1:5]      # celles de la barre d'onglets
CONTEXTS = PAGES[5:]   # sans onglet : l'icône « back » à la place
BAR_IDS = ("bg", "tab", "back")  # ce que le module tient lui-même en bas de page
FX_FIXED = {"tlc.heading", "tlc.title", "shelf{i}.src", "inv.paper"}
# Les cases d'objets suivent aussi le changement de catégorie (N_ListInOut_00) : leur propre valeur.
FX_OWN = {"item{i}": "inv.fx"}
# Les opacités que le module publie lui-même, déjà multipliées par celle du contenu (PublishAlpha) :
# fiches, voiles, parties de la page des relations et de la fiche d'habitant.
FX_CARDS = {"map.card_fx", "map.veil", "map.mii_fx", "map.wait_fx",
            "inv.card_fx", "inv.body_fx", "inv.veil", "inv.left_fx", "inv.right_fx",
            "rel.fx", "rel.web_fx", "rel.sel_fx", "rel.hero_fx",
            "sel.fx", "sel.rank_fx", "sel.food_fx", "sel.piece_fx",
            "r{i}.mark_fx", "sel.mark_fx", "bubble{i}.fx"}  # [SEEN] les bulles (src/thoughts.h)
# [BUILD] [SHOP] [STUDIO] [NEWS] [JOURNAL] [DESSIN] [MII] [LOGO] : les opacités que ces pages publient par PageTick::Alpha.
FX_KIT = re.compile(r"(build|shop|studio|news|journal|draw|editor|logo)\.(\w*_)?(fx|veil)")
MAX_MANIFEST = 4 * 1024 * 1024  # limite de l'hôte (mod_package_io.h)


def inject_fx(manifest: dict) -> int:
    """Donne aux images du contenu "tint_bind": "fx.<page>" et une table de 256 teintes : la teinte de
    l'image, son opacité multipliée par celle que publie le module (0 à 255, l'indice). Le manifeste
    source n'est pas modifié. Laissées telles quelles : fond et barre du bas (BAR_IDS),
    FX_FIXED, préchargements (2 × 2 px ou invisibles) et images qui ont déjà leur table. Celles dont
    le tint_bind est dans FX_CARDS gardent leur valeur et reçoivent la même table. Tant que la valeur
    n'est pas publiée, l'hôte garde la teinte d'origine (mod_ui_widget_state.cpp:92-99). Renvoie le
    nombre d'images concernées."""
    table = lambda tint: [f"#{((tint >> 24) * a + 127) // 255:02X}{tint & 0xFFFFFF:06X}" for a in range(256)]
    count = 0
    for page in manifest["pages"]:
        for w in page["widgets"]:
            if w["type"] != "image":
                continue
            own = w.get("tint_bind")
            if own is not None:
                if "tint_colors" in w:
                    continue
                if own not in FX_CARDS and not FX_KIT.fullmatch(own):
                    fail(f"page {page['id']} : tint_bind {own!r} sans table ni entrée dans FX_CARDS")
            elif w.get("id", "").startswith(BAR_IDS):
                continue
            elif FX_FIXED & {w.get(k) for k in ("src", "src_bind", "src_format")}:
                continue
            elif w["rect"][2] <= 2 and w["rect"][3] <= 2:
                continue
            text = w.get("tint", "#FFFFFFFF").lstrip("#")
            tint = int(text, 16) | (0xFF000000 if len(text) <= 6 else 0)
            if not tint >> 24:
                continue
            w["tint_bind"] = own or FX_OWN.get(w.get("id"), FX_PAGE + page["id"])
            w["tint_colors"] = table(tint)
            count += 1
    if not count:
        fail("aucune image de contenu à fondre")
    return count


# [WAVE] La vague qui change la page (src/page_wave.h, Layout/Menu_ShopFade_00 du jeu) : les mêmes widgets sur chaque
# page, deux fois sur celles qui ont des onglets : sous leur barre entre deux onglets (wave.a), sur tout sinon (wave.b).
WAVE_FADES = 8          # tlc::wave::Fades
WAVE_TALL = (296, 216, 156, 112)  # tlc::wave::Tall
WAVE_BLACK = 100        # tlc::wave::BlackMost
WAVE_EDGES = 64         # tlc::wave::MostEdges
WAVE_BAND = 400         # la couche de derrière, sous son bord


def wave_looks() -> list[tuple[str, str, str]]:
    """Les couleurs de src/page_wave.h : devant, son motif, derrière."""
    text = (ROOT / "src/page_wave.h").read_text("utf-8")
    table = text[text.index("Looks{{"):text.index("}};", text.index("Looks{{"))]
    looks = re.findall(r"\{0x(\w{6}), 0x(\w{6}), 0x(\w{6}), \d\}", table)
    want = (f"Fades = {WAVE_FADES};", "Tall{%d, %d, %d, %d};" % WAVE_TALL, f"BlackMost = {WAVE_BLACK};", f"MostEdges = {WAVE_EDGES};")
    if len(looks) != 10 or any(w not in text for w in want):
        fail("src/page_wave.h et tools/build.py ne disent pas la même vague")
    return looks


def inject_wave(manifest: dict) -> int:
    """Ajoute la vague à chaque page du manifeste empaqueté (le source n'est pas modifié). Renvoie le nombre de widgets."""
    fades = [round(255 * k / (WAVE_FADES - 1)) for k in range(WAVE_FADES)]
    front, print_, back = ([f"#{a:02X}{look[i]}" for look in wave_looks() for a in fades] for i in range(3))
    black = [f"#{a:02X}000000" for a in range(WAVE_BLACK + 1)]
    plain = "module:tlc:swell:plain"

    def image(rect: list, need: str, tint_bind: str, colors: list, **more: str) -> dict:
        return {"type": "image", "rect": rect, "tint": "#FFFFFFFF", "need_bind": need, "tint_bind": tint_bind,
                "tint_colors": colors, **more}

    def curtains(s: str) -> list[dict]:
        def edge(layer: str, side: str, colors: list) -> list[dict]:
            return [image([0, 0, 1240, tall], f"wave.{s}{k}", "wave.tint", colors, src_bind=f"wave.{side}",
                          y_bind=f"wave.{layer}_{side}", id=f"wave.{s}.{layer}.{side}{k}") for k, tall in enumerate(WAVE_TALL)]

        def body(layer: str, side: str, colors: list, height: int, **more: str) -> dict:
            low = side == "low"
            return image([0, 0 if low else -height, 1240, height], f"wave.{s}", more.pop("tint_bind", "wave.tint"), colors,
                         **({"src": plain} | more), y_bind=f"wave.{layer}_{'under' if low else 'over'}")

        out = [image([0, 0, 1240, 1080], f"wave.{s}", "wave.black", black, src=plain, id=f"wave.{s}.black")]
        for side in ("low", "high"):
            # Derrière, une bande seulement : plus loin, l'autre couche la couvre toujours (tests/test_wave.inc).
            out += [body("back", side, back, WAVE_BAND, id=f"wave.{s}.back.{side}"), *edge("back", side, back)]
        for side in ("high", "low"):  # celui du bas passe devant, comme dans le jeu
            out += [body("front", side, front, 1080, id=f"wave.{s}.front.{side}"),
                    {**body("front", side, print_, 1080, src_bind="wave.print", tint_bind="wave.print_tint"), "src": None},
                    *edge("front", side, front)]
        out = [{k: v for k, v in w.items() if v is not None} for w in out]
        # Rien de la page cachée ne reçoit un toucher.
        return out + [{"type": "rect", "id": f"wave.{s}.block", "rect": [0, 0, 1240, TAB_BAR_TOP if s == "a" else 1080],
                       "bg": "#00000000", "color": "#00000000", "need_bind": f"wave.shut_{s}", "input_block": True}]

    ahead = [{"type": "image", "rect": [0, 0, 2, 2], "tint": "#00FFFFFF", "need_bind": "wave.ahead", **src}
             for src in ({"src": "module:tlc:swell:{i}", "repeat": WAVE_EDGES, "repeat_dx": 2, "repeat_bind": "wave.ahead"},
                         {"src": plain}, {"src_bind": "wave.print"})]
    count = 0
    for page in manifest["pages"]:
        # [LOGO] Vide et grand comme l'écran : quand « ui.again » change, l'hôte redessine tout et redemande les images
        # refusées (src/ask_again.h).
        page["widgets"].insert(0, {"type": "rect", "id": "again", "rect": [0, 0, 1240, 1080], "bg": "#00000000",
                                   "color": "#00000000", "need_bind": "ui.again"})
        count += 1
        if page["id"] == "logo":
            continue
        widgets = page["widgets"]
        if page["id"] in TABS:
            at = next(i for i, w in enumerate(widgets) if w.get("id") == "tab0")
            widgets[at:at] = (more := curtains("a"))
            count += len(more)
        # Sous les derniers messages de l'hôte : ils ne viennent que sans images.
        widgets += (more := curtains("b") + copy.deepcopy(ahead))
        count += len(more)
    return count


def manifest_size(manifest: dict) -> int:
    """Octets du manifeste tel qu'il est empaqueté."""
    size = len(encode_json(manifest))
    if size > MAX_MANIFEST:
        fail(f"manifeste de {size} octets, plus que la limite de l'hôte ({MAX_MANIFEST})")
    return size


def encode_json(o: object) -> bytes:
    return json.dumps(o, ensure_ascii=False, separators=(",", ":")).encode()


def write_layout(manifest: dict) -> None:
    """Les widgets de chaque page, dans l'ordre où l'hôte les dessine, pour l'hôte simulé des tests
    (tests/test_motion.inc) : une ligne par widget, champs séparés par « | »."""
    keys = ("id", "type", "src", "src_bind", "src_hold", "src_fade_ms", "x_bind", "y_bind", "scale_bind",
            "tint_bind", "need_bind", "repeat", "repeat_bind", "repeat_dx", "repeat_dy", "repeat_cols", "repeat_row_dy")
    defaults = {"src_hold": True, "src_fade_ms": 0, "repeat": 1, "repeat_dx": 0, "repeat_dy": 0, "repeat_cols": 0,
                "repeat_row_dy": 0}
    lines = []
    for p in manifest["pages"]:
        for w in p["widgets"]:
            if "src_format" in w:  # « @nom » : la valeur de « bind », comme dans page_images.txt
                w = {**w, "src": w["src_format"].replace("%d", "@" + w["bind"])}
            lines.append("|".join([p["id"], *(str(v) for v in w["rect"]),
                                   *(str(int(v) if isinstance(v := w.get(k, defaults.get(k, "")), bool) else v)
                                     for k in keys)]) + "\n")
    (BUILD / "page_layout.txt").write_text("".join(lines), "utf-8")


def check_scrolls(manifest: dict) -> None:
    """Un widget défilant est placé en coordonnées du canevas, pas relativement à sa région."""
    for page in manifest["pages"]:
        regions = {s["id"]: s["rect"] for s in page.get("scrolls", [])}
        for w in page["widgets"]:
            if "scroll" not in w:
                continue
            x, y, width, height = regions[w["scroll"]]
            if not (x <= w["rect"][0] < x + width and y <= w["rect"][1] < y + height):
                fail(f"widget hors de sa région {w['scroll']} : {w['rect']}")


TAB_BAR_TOP = 948  # haut de la barre d'onglets


def check_pages(manifest: dict) -> None:
    """Douze pages : le logo d'abord, une par onglet, puis celles que le jeu ouvre (PAGES). Chaque action
    et chaque page nommée existe. Sous TAB_BAR_TOP : le fond, la barre d'onglets ou l'icône « back », le
    retour (BAR_IDS) ; une page sans onglet dispose aussi du milieu de la barre (id « <mot>.bar… »,
    x de 160 à 1080)."""
    ids = [p["id"] for p in manifest["pages"]]
    if ids != PAGES:
        fail(f"pages inattendues : {ids}")
    numbers = {b.get("equals"): b.get("when_equal", {}).get("page") for b in manifest.get("page_binds", [])
               if b.get("point") == "nav.tab"}
    if numbers != dict(enumerate([*TABS, *CONTEXTS, "logo"])):  # tlc::nav::Page
        fail(f"page_binds : {numbers}")
    actions = manifest.get("actions", {})
    targets = [a for a in actions.values() if a.get("kind") == "page"]
    for b in manifest.get("page_binds", []):
        targets += [b[k] for k in ("when_equal", "when_not_equal") if k in b]
    if bad := [t["page"] for t in targets if t.get("page") not in ids]:
        fail(f"pages inconnues : {bad}")
    for page in manifest["pages"]:
        regions = {s["id"]: s["rect"] for s in page.get("scrolls", [])}
        # La liste d'une boutique passe derrière la vague du bas, dessinée sur elle.
        if bad := [y + h for x, y, w, h in regions.values() if y + h > (980 if page["id"] == "boutique" else TAB_BAR_TOP)]:
            fail(f"page {page['id']} : défilement sous la barre d'onglets ({bad})")
        tabs = 0
        for w in page["widgets"]:
            for key in ("on_tap", "on_hold", "drop_action"):
                if key in w and w[key] not in actions:
                    fail(f"page {page['id']} : action inconnue {w[key]!r}")
            wid = w.get("id", "")
            for key in ("src_fade_ms", "src_fade_bind"):
                if key in w:  # cause du graphe des relations resté sur l'ancien (0.6.0)
                    fail(f"page {page['id']} : {key} interdit. L'hôte dessine d'abord l'ancienne image, puis ne "
                         f"redessine que ce qui a changé (la vague) : l'ancienne reste à l'écran")
            # Les onglets sont au module : celui demandé s'allume et s'enfonce avant que la page tourne.
            tabs += w["type"] == "image" and re.fullmatch(r"tab\d", wid) is not None \
                and w.get("src_bind") == f"{wid}.src" and w.get("scale_bind") == f"{wid}.s"
            if page["id"] in CONTEXTS and re.match(r"(build|shop|studio|editor)\.bar", wid):
                if not (160 <= w["rect"][0] and w["rect"][0] + w["rect"][2] <= 1080):
                    fail(f"page {page['id']} : {wid} sort du milieu de la barre")
                continue
            if page["id"] == "logo" or wid.startswith(BAR_IDS) or "scroll" in w or "y_bind" in w:
                continue
            x, y, width, height = w["rect"]
            count = w.get("repeat", 1)
            bottom = y + height + max(0, count - 1) * w.get("repeat_dy", 0)
            if bottom > TAB_BAR_TOP:
                fail(f"page {page['id']} : {w.get('src') or w.get('src_bind') or w.get('text') or wid} "
                     f"descend jusqu'à {bottom}, sous la barre d'onglets")
        if tabs != (len(TABS) if page["id"] in TABS else 0):
            fail(f"page {page['id']} : {tabs} onglets")
        by_id = {w.get("id"): w for w in page["widgets"]}
        if "fx.beat" not in by_id:
            fail(f"page {page['id']} : sans fx.beat, rien n'y bouge à 60 images/s")
        for wid, where, pages in (("back", [0, 948, 160, 132], [c for c in CONTEXTS if c != "mii"]),):
            here = wid in by_id and by_id.get(f"{wid}.tap", {}).get("rect") == where
            if here != (page["id"] in pages):
                fail(f"page {page['id']} : {wid} manque, ou n'est pas à sa place")


# Vibration (décision du joueur) : très légère et rare. Les seules actions, et le seul bouton, qui vibrent.
FELT_ACTIONS = {"map_tap", "build_place"}
FELT_WIDGETS = {"build.p7.tap"}  # ranger la chose en main
HAPTIC_KINDS = ("tap", "write", "select", "drag", "drop", "marker", "refused", "hold", "swipe")


def check_touch(manifest: dict) -> None:
    """L'hôte fait vibrer chaque genre de geste qui n'est pas éteint nommément (mod_types_page.h,
    HapticsConfig), et prend la manette du jeu sans « nav: false » (mod_manifest.cpp, ParseNav)."""
    if manifest.get("nav") is not False:
        fail("nav doit valoir false")
    want = {"enabled": True, "respect_system": True, **dict.fromkeys(HAPTIC_KINDS, "off")}
    if manifest.get("haptics") != want:
        fail("haptics : tout est éteint par défaut, et le réglage du système respecté")
    felt = {name: a["haptic"] for name, a in manifest["actions"].items() if "haptic" in a}
    if felt != dict.fromkeys(FELT_ACTIONS, "light"):
        fail(f"actions qui vibrent : {felt}")
    felt = {w.get("id", ""): w["haptic"] for p in manifest["pages"] for w in p["widgets"] if "haptic" in w}
    if felt != dict.fromkeys(FELT_WIDGETS, "light"):
        fail(f"boutons qui vibrent : {felt}")


# [LANG] Une image qui porte des mots a la langue à la fin de sa clé : une clé écrite ici la prend de « ui.lang ».
SPOKEN = ("module:tlc:tab:", "module:tlc:button:", "module:tlc:sort:", "module:tlc:sheetbutton:", "module:tlc:return:")


def check_spoken(manifest: dict) -> None:
    for page in manifest["pages"]:
        for w in page["widgets"]:
            if w.get("src", "").startswith(SPOKEN) or (
                    w.get("src_format", "").startswith(SPOKEN)
                    and not (w["src_format"].endswith(":%d") and w.get("bind") == "ui.lang")):
                fail(f"page {page['id']} : image avec des mots, sans sa langue : {w.get('src') or w['src_format']}")


LITERAL = re.compile(r'//[^\n]*|/\*.*?\*/|\'(?:[^\'\\\n]|\\.)+\'|"((?:[^"\\\n]|\\.)*)"', re.S)
NOT_DRAWN = {"' of the game", "peak %zu KB", "Tomodachi Life Companion"}  # fins de lignes du journal, nom du module
GAME_NAMES = {"Parent", "Divorce"}  # des noms des fichiers du jeu, que notre table dit aussi


def check_words() -> None:
    """[LANG] Aucun mot à nous hors de src/language.cpp : ni lettre accentuée, ni phrase (sauf le journal, « TLC ... »),
    ni un texte de sa table. Le témoin n'est pas dans le module normal."""
    table = (ROOT / "src/language.cpp").read_text("utf-8")
    own = {m for m in re.findall(r'\{Word::\w+, "([^"]*)"\}', table) if re.search(r"[^\W\d_]{2}", m)} - GAME_NAMES
    if len(own) < 50:
        fail("la table des mots de src/language.cpp n'a pas été reconnue")
    for path in sorted((ROOT / "src").glob("*.[ch]*")):
        if path.name in ("language.cpp", WITNESS.name, "witness.h"):
            continue
        text = path.read_text("utf-8")
        for m in LITERAL.finditer(text):
            said = m.group(1)
            if not said or said.startswith("TLC ") or said in NOT_DRAWN or \
                    text[text.rfind("\n", 0, m.start()) + 1:m.start()].lstrip().startswith("#"):
                continue
            if said in own or re.search(r"[^\x00-\x7f]", said) or re.search(r"[A-Za-z]{2,}[ ']+[A-Za-z]{2,}", said):
                line = text.count("\n", 0, m.start()) + 1
                fail(f"un mot hors de src/language.cpp : {path.name}:{line} : {said!r}")


def check_walk(manifest: dict) -> None:
    """Autant de places pour les images des habitants que living::Walk en demande."""
    most = int(re.search(r"MostAhead = (\d+)", (ROOT / "src/living_map.h").read_text("utf-8"))[1])
    if not any(w.get("src_bind") == "walk.a{i}" and w["repeat"] == most for p in manifest["pages"] for w in p["widgets"]):
        fail("walk.a{i} du manifeste et Walk::MostAhead ne disent pas la même chose")


def check_pad(manifest: dict) -> None:
    """[GO] Les touches enfoncées pour le joueur (src/pad_driver.h) : une règle et une action par touche, gardées par ce
    que le module publie, jamais par un toucher ni une page ; ni Plus ni Minus."""
    keys = re.findall(r'\{"(pad\.\w+)", "(pad\.press\.\w+)", "([^"]+)"\}', (ROOT / "src/pad_driver.cpp").read_text("utf-8"))
    want = {a: {"kind": "button", "button": t, "frames": 2, "enabled_bind": b} for b, a, t in keys}
    if len(keys) != 20 or {n: a for n, a in manifest["actions"].items() if a["kind"] == "button"} != want:
        fail("les touches du manifeste et de src/pad_driver.cpp ne sont pas les mêmes")
    if manifest.get("enforce_gate") != {"point": "pad.on", "max": 1} or \
            manifest.get("enforce") != [{"action": a, "every_ms": 1} for _, a, _ in keys]:
        fail("enforce : une règle par touche, gardée par pad.on")
    text = json.dumps([manifest["pages"], manifest["page_binds"]])
    if "pad.press" in text or {"Plus", "Minus"} & {t for _, _, t in keys}:
        fail("une touche du jeu ne part que du module")


def check_manifest(manifest: dict) -> None:
    check_pad(manifest)
    if manifest["title_id"] != TITLE:
        fail("title_id du manifeste incorrect")
    check_scrolls(manifest)
    check_glyphs(manifest)
    check_tints(manifest)
    check_pages(manifest)
    check_touch(manifest)
    check_spoken(manifest)
    check_labels(manifest)
    check_words()
    check_walk(manifest)


def add_witness(manifest: dict) -> None:
    """Le paquet de test se reconnaît : un point orange en haut à droite de chaque page tant qu'il
    enregistre (witness.on). Le nom du manifeste reste le même."""
    manifest["_note_temoin"] = "PAQUET DE TEST : enregistre des images de l'ecran du haut dans le dossier temoin."
    for page in manifest["pages"]:
        page["widgets"].append({"type": "rect", "id": "bg.witness", "rect": [1224, 4, 12, 12], "bg": "#FFFF5000",
                                "color": "#00000000", "need_bind": "witness.on"})


def package(witness: bool = False) -> Path:
    library = compile_module(witness)
    data = library.read_bytes()
    inside = f"modules/{PLATFORM}/{TITLE}.so"
    manifest = json.loads((ROOT / "package/dualscreen/manifest.json").read_text(encoding="utf-8"))
    check_manifest(manifest)
    if witness:
        add_witness(manifest)
    inject_wave(manifest)
    inject_fx(manifest)
    check_tints(manifest)
    manifest_size(manifest)
    module = {"abi": 1, "build_ids": build_ids(), "texture_readback": True,
              "libraries": {PLATFORM: {"path": inside, "sha256": hashlib.sha256(data).hexdigest()}}}
    manifest |= {"requires_module": True, "module": module}
    version = VERSION + ("-temoin" if witness else "")
    meta = {"format": 1, "type": "dual-screen-mod", "title_id": TITLE, "name": manifest["name"],
            "version": version, "min_runtime": manifest["min_runtime"], "requires_module": True,
            "module": module}
    files = {"package.json": encode_json(meta), "dualscreen/manifest.json": encode_json(manifest),
             f"dualscreen/{inside}": data,
             **{f"dualscreen/text/{lang}.msbt": write_msbt(words) for lang, words in read_labels().items()}}  # chemins du manifeste relatifs à dualscreen/
    if bad := [n for n in files if Path(n).suffix not in PACKAGE_SUFFIXES]:
        fail(f"fichiers interdits dans le paquet : {bad}")
    DIST.mkdir(exist_ok=True)
    archive = DIST / f"{TITLE}-TomodachiLifeCompanion-{version}.dsmod.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for name in sorted(files):  # ordre et dates fixes : archive reproductible
            info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            z.writestr(info, files[name])
    print(f"{archive.relative_to(ROOT)}  {archive.stat().st_size} octets  "
          f"sha256 {hashlib.sha256(archive.read_bytes()).hexdigest()}")
    return archive


if __name__ == "__main__":
    command = sys.argv[1] if len(sys.argv) > 1 else ""
    if command not in {"test", "package", "temoin", "all"}:
        raise SystemExit(__doc__)
    if command in {"test", "all"}:
        test(sys.argv[2:])
    if command in {"package", "all"}:
        package()
    if command == "temoin":
        package(witness=True)
