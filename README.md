<p align="center"><img src="images/logo.webp" width="300" alt="Tomodachi Life Companion"></p>

<h3 align="center">Tomodachi Life Dual Screens</h3>

<p align="center">
  <b><a href="#install">Install</a></b> · <a href="#questions">Questions</a> · <a href="#open-source">Open source</a> · <a href="README.fr.md">Français</a>
</p>

<p align="center"><img src="images/mii_en.svg" alt="To see Miis, open the game's resident list once."></p>

<p align="center"><img src="images/hero.png" width="560" alt="On top, the game: Gébril on his doorstep, Lamine on the road. Below, the companion's map shows both at the same places."></p>

<p align="center"><sub>A free module for <a href="https://github.com/igawa6/eden-duo">Eden Duo</a>, on the AYN Thor. Unofficial, not affiliated with Nintendo.</sub></p>

## Everyone, right where they are

The map below follows your island: who is out, where they stand, who is at home and who has something to tell you. It is drawn with the game's own models, seen from the same angle, in the light of the hour. When marks flash above a Mii in the game, they flash on the map too.

## Tap someone, the game goes to them

One tap on a resident opens their card, and the game takes you there.

<p align="center"><img src="images/visite.png" width="560" alt="Below, Tim's card is open on the map. On top, the game is in his home."></p>

## Who would love this?

Walk into a shop and its page opens. Tap a dish or a resident: the “?” marks what they have never tasted. For clothes and interiors, you see who has what.

<p align="center"><img src="images/magasins.png" width="560" alt="The food shop is open on top. Below, a dish is selected: a question mark shows who has never tasted it, a heart that Tim loves it."></p>

<p align="center">
  <img src="images/suit_vetements.png" width="49%" alt="The clothes shop on top, the residents' outfits below">
  <img src="images/suit_deco.png" width="49%" alt="The interior shop on top, the houses and interiors below">
</p>

## Build with both screens

Move, turn and place from below, and watch your island on top.

<p align="center"><img src="images/construire.png" width="560" alt="The island builder is open on top, with a tree in hand. Below, a round pad and buttons to turn it, put it away or place it."></p>

## Your residents, and what ties them together

Happiness, stomach, outfit, home. Then the web of their relationships, one tap away.

<p align="center">
  <img src="images/fiche.png" width="49%" alt="The island on top, Gébril's profile below">
  <img src="images/relations.png" width="49%" alt="The island on top, the web of relationships and Gébril's friendship with Cyrine below">
</p>

## Make a Mii, and keep track

See which part of the face is open and how far you have moved each setting, then which personalities your island already has. The second picture is an example.

<p align="center"><img src="images/mii.png" width="560" alt="The Mii editor on top, open on the eyes. Below, the eyes light up, above the personalities of the residents."></p>

<p align="center"><img src="images/mii_reglages.png" width="560" alt="Bottom screen, an example: the eyes are three steps higher, two steps wider apart and one step bigger than at the start."></p>

## Your island's journal

New friends, new neighbours, new buildings: what changed from one save to the next. Here is an example.

<p align="center"><img src="images/journal.png" width="560" alt="An example journal: Gébril reaches level 4, Gébril and Lamine become friends, the supermarket opens, Tim moves in."></p>

## Draw, with your tools at hand

Tools and colours sit below while you draw on top. Any creation can open full size as a pattern, like the examples below.

<p align="center"><img src="images/dessin.png" width="560" alt="Face paint on top. Below, the ten drawing tools, with the pencil selected, and nine colours."></p>

<p align="center">
  <img src="images/creations.png" width="49%" alt="Bottom screen: the gallery of creations">
  <img src="images/patron.png" width="49%" alt="Bottom screen: a T-shirt's full-size pattern with its colours">
</p>

## Install

1. Download the `.dsmod.zip` file from [Releases](../../releases). Do not unzip it.
2. In Eden Duo, long-press the game, then **Add-ons** → **Install** → **Dual screen mods**, and pick the file.
3. Start the game and go to your island. The companion appears below.

## Compatibility

This is a trial version, played so far on one console and one island.

| Console | AYN Thor. No other device tried. |
|---|---|
| **Eden Duo** | 1.4.1 or later |
| **Game** | *Tomodachi Life: Living the Dream*, 1.0.4. 1.0.0 is accepted too, without live updates, and has not been tried |

The game is not included: you need your own copy, already set up in Eden Duo.

## What it never does

- **Touch your save.** It only reads. When you tap, it can press the game's buttons for you, never to buy, sell or save.
- **Spoil a surprise.** What you have not discovered stays hidden.
- **Send anything.** It opens no connection.

## Questions

<details>
<summary><b>Is everything live?</b></summary>

Almost. Where residents are, their bubbles, your money, your items and what you build follow the game as you play, usually within a few seconds. Painted ground, profiles, relationships and the journal come from your last save.

Following the game live needs version 1.0.4 of the game. With 1.0.0, the companion shows your last save.
</details>

<details>
<summary><b>Can I buy or build from the bottom screen?</b></summary>

Build, yes: a tap below picks up, turns or places a piece in your game. Buy, no: the bottom helps you choose, and buying stays on top.
</details>

<details>
<summary><b>Someone is out, but not on the map?</b></summary>

The companion only places the residents it is sure about.
</details>

<details>
<summary><b>Why is a resident just a silhouette?</b></summary>

Portraits come from the game's picture. Open the resident list once, with the cursor on someone else.
</details>

<details>
<summary><b>The companion says "MODULE NOT LOADED"?</b></summary>

Your version of the game or of Eden Duo is not supported. Check the reason shown and the compatibility table.
</details>

<details>
<summary><b>How do I remove it?</b></summary>

From the same <b>Add-ons</b> menu. Your save stays as it is.
</details>

## Open source

All the code is here, free to read, change and share. To build the package, you need Python 3, the Android NDK and the Visual Studio C++ build tools:

```powershell
python tools/build.py all
```

A report from a real console is worth a lot: [open an issue](../../issues), in English or French. Before sending code, see [CONTRIBUTING.md](CONTRIBUTING.md). The documentation is in French: [progress](docs/PROGRESS.md), [known issues](docs/KNOWN_ISSUES.md), [how the game's memory is read](docs/MEMORY_MAP.md). Please never attach game files, saves or keys.

## Licence

Code under [GPL-3.0-or-later](LICENSE). An unofficial fan project, not affiliated with Nintendo. *Tomodachi Life*, its characters and its pictures belong to Nintendo: the images of this page are not covered by that licence. No game files come with the module.
