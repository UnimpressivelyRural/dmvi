# Building DMVI

`scripts/dmvi.luau` needs no building. `dmvi.asi` is built on Linux with MinGW-w64 and Rust:

```sh
sudo apt install g++-mingw-w64-x86-64-win32
rustup target add x86_64-pc-windows-gnu
git clone https://github.com/letilav0/VISE
cd src
V="$PWD/../VISE" ./build.sh
```

`V` is the path to the VISE checkout. The result is `src/dmvi.asi`.

## The download itself

`tools/release.sh OUT_DIR` builds the zip from the last commit, on Ubuntu 24.04. It uses fixed versions of everything, so you should get the same files as in the release, byte for byte.

Releases are built by GitHub with that script ([release.yml](.github/workflows/release.yml)), and GitHub signs where they came from. To check a download:

```sh
gh attestation verify DMVI-1.0.0-beta.3.zip --repo UnimpressivelyRural/dmvi
```

## What is in `src`

| Part | What it does |
|---|---|
| `dmvi.cpp` | The plugin: follows the shop, talks to the script, saves the plate |
| `plate_center.hpp`, `letter_strip.hpp` | Centring of plates with an odd number of letters |
| `plate_styles.hpp`, `plate_counter.hpp` | Finding, sorting and previewing the plate styles |
| `plate_look.hpp` | The big preview |
| `shop_buy.hpp`, `wallet.hpp` | Buying a style through the shop, and seeing that it was paid |
| `game_hints.hpp` | Hides the game's own button hints while DMVI is open |
| `style_looks.inc` | Which pictures each of the 38 plates uses, as numbers |
| `pad_hook.hpp`, `game_input_find.cpp` | Keeps the shop from reacting while you type |
| `letter-sheet/` | Rust library that reads the plate pictures from your own game files |
| `make_assets.py` | Makes `ui_font.inc` and `style_names.inc` |
