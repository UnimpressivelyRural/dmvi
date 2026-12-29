<p align="center">
  <img src="docs/banner.png" alt="DMVI, custom plates for GTA VI" width="100%">
</p>

<h1 align="center">DMVI</h1>

<p align="center"><b>Department of Modified Vehicles.</b><br>
Type your own license plate in GTA VI, on any of the game's plate styles, right in the mod shop.</p>

<p align="center">
  <a href="https://github.com/UnimpressivelyRural/dmvi/releases"><b>Download the beta</b></a> ·
  <a href="#step-2-install-dmvi">Install</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#troubleshooting">Troubleshooting</a> ·
  <a href="https://github.com/UnimpressivelyRural/dmvi/issues/new/choose">Report a bug</a>
</p>

**Download:** [https://github.com/UnimpressivelyRural/dmvi/releases](https://github.com/UnimpressivelyRural/dmvi/releases)

<p align="center"><img src="docs/typing.gif" alt="Typing BAD IDEA on the DMVI screen, then trying it on six plates" width="100%"></p>

<p align="center"><sub>DMVI's own screen, recorded outside the game with sample plates. In the game you see the game's plates.</sub></p>

> [!NOTE]
> **This is a beta.** It works on the PC it was made on, and now it needs other people's. If something breaks, [tell us](https://github.com/UnimpressivelyRural/dmvi/issues/new/choose).

> [!WARNING]
> **Tested on Larp-More-Better and Vodka-Continued only,** in their latest versions as of December 29, 2026. Other runners, and older or newer versions of these two, may not work. The same download is for both.

## Features

* **Type anything**, up to 8 letters, numbers and spaces.
* **All 38 of the game's plate styles** on one screen, by category, with your text on them before you pay.
* **Properly centred.** The game puts 5 and 7 letter plates half a letter off. DMVI fixes that.
* **Part of the mod shop.** Open the plates page and press one button. No menu, no hotkey to remember.
* **Honest prices.** A new plate style costs what the shop charges. Changing only the text is free.
* **Controller and keyboard**, with PlayStation or Xbox buttons to match what you're holding.
* **Plays well with [VI-Stance](https://github.com/embrayage/VI-Stance).** Tested together, so you can run both. DMVI doesn't need it.

<p align="center"><img src="docs/centred.jpg" alt="Two five letter plates in the game: off to the left without DMVI, in the middle with it" width="100%"></p>

## Before you start

| What | Notes |
|---|---|
| Windows 11 | Windows 10 is untested. |
| The game already running on your PC, **build 1.0.2.1** | This project does not include the game or a way to run it, and cannot help you get either. Use a copy you own. |
| [VISE](https://github.com/letilav0/VISE) installed in that game | The mod loader. Tested with 1.2.1. |
| A controller or a keyboard | Either one works. |

This is for single-player, offline play.

> [!IMPORTANT]
> Don't run DMVI together with another mod that changes plates, such as VanIty. They change the same part of the game.

## Step 1: Install VISE

1. Open the [latest VISE release](https://github.com/letilav0/VISE/releases/latest) and follow the instructions on the [VISE page](https://github.com/letilav0/VISE#readme).
2. Start the game once, then close it. You should have a `plugins` folder and a `scripts` folder next to the program that runs the game.

## Step 2: Install DMVI

1. Close the game.
2. Download `DMVI-<version>.zip` from [Releases](https://github.com/UnimpressivelyRural/dmvi/releases) and extract it.
3. Copy `dmvi.asi` into the `plugins` folder.
4. Copy `dmvi.luau` into the `scripts` folder.

## Step 3: Get a plate

1. Drive a car you own into a mod shop and open **Cosmetics > Plates**.
2. Press **Triangle**, **Y** or **T**. The button is shown next to the plate categories.
3. Type your text, pick a style, and press **Save** or **Buy**.

![The game's plates page, with ENTER DMVI next to the categories](docs/shop.jpg)

**Save** means you have that style already, so only the text changes, for free. **Buy** means it's a new style: DMVI buys it from the shop for you, at the shop's price.

## Controls

| | PlayStation | Xbox | Keyboard |
|---|---|---|---|
| Open, on the plates page | Triangle | Y | T |
| Type | D-pad and Cross | D-pad and A | Just type |
| Delete | Square | X | Backspace |
| Plate styles | Up from the top row | Up from the top row | Arrow keys, up from the top row |
| Next category | L1 / R1 | LB / RB | |
| Save or buy | Triangle | Y | Enter |
| Back, or cancel | Circle | B | Esc |

## Known limitations

* Tested only on Larp-More-Better and Vodka-Continued, in their latest versions as of December 29, 2026.
* Tested on one PC: Windows 11, a DualShock 4 over Bluetooth, a 1920x1080 screen. DualSense and Xbox controllers and other screen shapes are untested.
* Letters, numbers and spaces only. The game's plate lettering has no symbols.
* Plates can only be changed in a mod shop.
* It leaves stolen vehicles alone. Even the Department of Modified Vehicles has standards.
* It only works on game build 1.0.2.1.

## Troubleshooting

| Problem | Try |
|---|---|
| No button on the plates page | Check that `dmvi.asi` is in `plugins`, `dmvi.luau` is in `scripts`, and that `dmvi-log.txt` appeared next to the plugin. |
| "dmvi.asi is an older version", or "dmvi.luau is" | The two files are from different downloads. Replace both, then restart the game. |
| "The shop didn't sell that plate" | Check that you have enough money. If you do, report it with the name of the plate. |
| No plate styles on Larp-More-Better | Update to 1.0.0-beta.2 or newer. |
| Letters are off-centre, or the big plate stays blank | Remove other plate mods. Check that the game is build 1.0.2.1. |
| The game closes | [Report it](https://github.com/UnimpressivelyRural/dmvi/issues/new/choose) with the logs **before you start the game again**. The log starts over each time. |

## Reporting a bug

[Open an issue](https://github.com/UnimpressivelyRural/dmvi/issues/new/choose) and attach:

* `dmvi-log.txt`, from the `plugins` folder
* `vise.log`, from next to the program that runs the game

Say what you did just before, and add a screenshot if you can. Look through the logs before you post them: they can contain folder names from your PC.

Most useful right now: other controllers, screens that aren't 1920x1080, and other cars.

## Updating and removing

* **Update:** close the game and replace both files.
* **Remove:** delete `dmvi.asi` and `dmvi.luau`, and anything in `plugins` that starts with `dmvi-`.

## Build it yourself

See [BUILD.md](BUILD.md). To check what the mod does on your PC, see [SECURITY.md](SECURITY.md).

## Credits

Made by **[UnimpressivelyRural](https://github.com/UnimpressivelyRural)** (idea, design, testing in game) and **[Claude](https://claude.com/claude-code)** by Anthropic (code, artwork).

Built with the help of:

* [VISE](https://github.com/letilav0/VISE) (MIT), which DMVI runs on
* [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) (MIT or Apache 2.0), which reads the game's texture files
* [Kerosene](https://github.com/ACDevkit/Kerosene) (MIT), for how to hold back controller input, where the money is counted, and part names
* [Saira Extra Condensed](https://fonts.google.com/specimen/Saira+Extra+Condensed) (SIL Open Font License 1.1), the lettering of the screen

**This project is largely AI-generated.** See [AI_DISCLOSURE.md](AI_DISCLOSURE.md).

## Legal

[MIT license](LICENSE). Third-party notices are in [NOTICES.txt](NOTICES.txt) and [licenses](licenses).

DMVI is a fan-made mod. It is not affiliated with or endorsed by Rockstar Games, Take-Two Interactive or VISE, and it ships no game files. Game names and screenshots belong to their owners.
