# Orbita

A PS5-style home screen for jailbroken PlayStation 4 consoles. It launches games and apps, shows trophies and play time, and can open with the PS button instead of the stock menu.

![Home screen with favourites](docs/screenshots/home.jpg)

## Features

- **Home screen:** Games and Media tabs, per-title backgrounds, recently played and newly installed titles first, optional 12-tile limit.
- **Library:** All / Games / Apps; sort by recent, name (A-Z or Z-A) or size.
- **Favourites:** up to 7 games and apps on an arc at the bottom of the screen.
- **Folders:** create, rename, or import them from the PS4 menu.
- **Trophies:** per game or as a full list, with the date earned.
- **Widgets:** controllers, storage, trophy totals, play time.
- **Patches:** toggle GoldHEN patches for the selected game.
- **Title management:** information, rename, close, delete.
- **Personalisation:** a theme made from your screenshots, interface sounds.
- **System:** open Orbita with the PS button, autostart after boot, rest mode, power off, update check.
- **Languages:** English and Russian.

## Screenshots

| Game page | Library |
|---|---|
| ![Game page](docs/screenshots/game.jpg) | ![Library](docs/screenshots/library.jpg) |

| Trophies | GoldHEN patches |
|---|---|
| ![Trophies](docs/screenshots/trophies.jpg) | ![Patches](docs/screenshots/patches.jpg) |

## Requirements

- A PS4 running GoldHEN or nexHEN.
- For the patch menu: patches already downloaded in GoldHEN.

## Installation

1. Download `Orbita-X.YY.pkg` from [Releases](../../releases).
2. Install it with Package Installer.
3. Launch Orbita. Main menu pinning and autostart are enabled automatically.
4. For autostart to work, switch on AutoRun in your HEN settings.

> [!WARNING]
> This is homebrew with full system access. To handle the PS button, the app remounts `/system` as writable and installs the `IFPS00002` service there. **Delete** really removes a game. Use at your own risk and back up your saves.

## Controls

| Button | Action |
|---|---|
| Left stick / D-pad | Move; press down from the tiles to reach buttons, cards and widgets |
| ✕ | Select, launch |
| ○ | Back |
| △ | Favourites |
| □ | Sort (in the library) |
| OPTIONS | Menu for a game, app or folder |
| PS (short press) | Open Orbita when the main menu is pinned |

## Files on the console

| Path | Contents |
|---|---|
| `/data/orbita/` | Logs, play time |
| `/data/orbita/themes/` | Your own theme pictures |
| `/data/orbita/goldhen.png`, `nexhen.png` | Custom HEN icon for the top bar |
| `/user/data/ifps5_*` | Settings, favourites, folders |

## Uninstalling

1. In Orbita's settings, turn off **Pin main menu** and **Open after boot**.
2. Delete the app.

The service and autostart files stay on the console. To remove everything, delete these over FTP:

- `/system/vsh/app/IFPS00002/` (requires write access to `/system`; do not touch neighbouring folders);
- `/data/payloads/orbita.bin` or `/data/nexHEN/payloads/orbita.elf`;
- the `orbita` line in your HEN's `payloads.ini`;
- `/data/orbita/` and `/user/data/ifps5_*`.

## Building

**GitHub Actions.** The build runs on every push, manually, or when a release is published. The PKG is uploaded as the `orbita-pkg` artifact and, for releases, attached to the release.

Release tags must look like `2.25` or `v2.25`. The update check reads releases from the repository the package was built in, which must be public.

**Locally (Linux).** You need `clang`, `lld`, `curl`, `libssl1.1` and [OpenOrbis Toolchain v0.5.4](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/tag/v0.5.4).

```bash
OO_PS4_TOOLCHAIN=/path/to/PS4Toolchain APP_VERSION=2.25 bash ps4/build.sh
```

Output: `ps4/build/Orbita-2.25.pkg`.

## Credits

- [OpenOrbis](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain): build toolchain.
- Itemzflow: `jb.prx`.
- GoldHEN and nexHEN.
- Apollo Save Tool: trophy database layout.
- [stb_image](https://github.com/nothings/stb) and [SQLite](https://sqlite.org).

## License

[GPL-3.0](LICENSE). Third-party components, fonts, sounds and game artwork belong to their respective owners.

This project is not affiliated with or endorsed by Sony Interactive Entertainment. PlayStation, PS4 and PS5 are trademarks of Sony.
