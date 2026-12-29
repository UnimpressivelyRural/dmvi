<p align="center">
  <img src="docs/banner.png" alt="DMVI, custom plates for GTA VI" width="100%">
</p>

<h1 align="center">DMVI</h1>

<p align="center"><b>Department of Modified Vehicles.</b><br>
Type your own license plate in GTA VI, on any of the game's plate styles.</p>

<p align="center">
  <a href="../../releases/latest"><b>Download</b></a> ·
  <a href="#install">Install</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#questions">Questions</a>
</p>

<!-- To add, a GIF: typing a plate, 6 to 8 seconds, letters dropping in, then the car with it on
<p align="center"><img src="docs/typing.gif" alt="Typing a plate in DMVI" width="100%"></p>
-->

## What it does

- **Type anything**, up to 8 letters, numbers and spaces.
- **Every plate style in the game**, by category, with your text on it before you save.
- **Properly centred.** The game sets 5 and 7 letter plates half a letter off. DMVI fixes that.
- **Right in the mod shop.** Open the plates page and press one button. No menu, no hotkey to remember.
- **Free of charge.** Your plate and its style cost nothing in game.
- **Controller and keyboard**, with PlayStation or Xbox buttons to match what you're holding.

<!-- To add, before and after: the same 5 letter plate, game on the left, DMVI on the right
<p align="center"><img src="docs/centred.png" alt="A five letter plate before and after DMVI" width="80%"></p>
-->

## Install

You need GTA VI **1.0.2.1** and [VISE](https://github.com/letilav0/VISE).

1. Download the zip from [Releases](../../releases/latest).
2. Put `dmvi.asi` in the `plugins` folder and `dmvi.luau` in the `scripts` folder, both next to your launcher's `.exe` where VISE is installed.
3. Start the game, drive into a mod shop, open the license plates page and press **Triangle**, **Y** or **T**.

**Updating:** replace both files. **Removing:** delete both files, and anything else next to the plugin that starts with `dmvi-`.

> [!IMPORTANT]
> Don't run DMVI together with another mod that changes plates, such as VanIty. They change the same part of the game.

## Controls

| | PlayStation | Xbox | Keyboard |
|---|---|---|---|
| Open, on the plates page | Triangle | Y | T |
| Type | D-pad and Cross | D-pad and A | Just type |
| Delete | Square | X | Backspace |
| Plate styles | Up from the top row | Up from the top row | Arrow keys, up from the top row |
| Next category | L1 / R1 | LB / RB | |
| Save | Triangle | Y | Enter |
| Back, without saving | Circle | B | Esc |

## Questions

**Can I use symbols?**
No. The game's plate lettering only has letters and numbers.

**It says I can't change the plate on a stolen vehicle.**
That's on purpose. Even the Department of Modified Vehicles has standards.

**Does it work online?**
It's made for story mode.

**Something's wrong.**
[Open an issue](../../issues) with a screenshot and `dmvi-log.txt`, which is next to the plugin.

## Build it yourself

See [BUILD.md](BUILD.md).

## Credits

Made by **[UnimpressivelyRural](https://github.com/UnimpressivelyRural)** (idea, design, testing in game) and **[Claude](https://claude.com/claude-code)** by Anthropic (code, artwork).

Built with the help of:

- [VISE](https://github.com/letilav0/VISE) (MIT), which DMVI runs on
- [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) (MIT or Apache 2.0), which reads the game's texture files
- [Kerosene](https://github.com/ACDevkit/Kerosene) (MIT), for how to hold back controller input and for part names
- [VanIty](https://github.com/properrrr/VanIty) by Proper, which showed where the game keeps what a plate looks like. DMVI contains none of its code or artwork
- [Saira Extra Condensed](https://fonts.google.com/specimen/Saira+Extra+Condensed) (SIL Open Font License 1.1), the lettering of the screen

## License

[MIT](LICENSE). Third-party notices are in [NOTICES.txt](NOTICES.txt) and [licenses](licenses).

DMVI is a fan-made mod. It isn't made or endorsed by Rockstar Games or Take-Two, and it ships no game files.
