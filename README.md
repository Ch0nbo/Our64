<p align="center">
  <img src="replay/meta/icon-gx2.png" alt="Our64" width="128">
</p>

# Our64

A Nintendo 64 emulator for the Wii U, running natively under [Aroma](https://aroma.foryour.cafe/).

Play your own N64 games on a Wii U: a native Wii U app under Aroma, no Virtual Console inject and no vWii.

By Chonbo (GitHub: [Ch0nbo](https://github.com/Ch0nbo)).

Our64 is built on top of the shoulders of giants. Modified for the Wii U:

- [Not64](https://github.com/extremscorner/not64) by Extrems, from Wii64 and Mupen64: the CPU recompiler.
- [GLideN64](https://github.com/gonetz/GLideN64) by Gonetz and contributors: the graphics, with a new backend for the Wii U's GPU.
- [libgui](https://github.com/dborth/libgui) by Daryl Borth: the menus.

Used as they are:

- [CafeGLSL](https://github.com/Exzap/CafeGLSL) by Exzap: compiles the graphics shaders on the console.
- [mupen64plus](https://github.com/mupen64plus): the per-game settings database and the JPEG decoder. Fetch covers'
  table of header CRCs (`covertitles.c`) comes from its mupen64plus.ini too.
- [cxd4](https://github.com/cxd4/rsp)'s RSP interpreter and [miniLZO](https://www.oberhumer.com/opensource/lzo/) by Markus Oberhumer.
- [FatFs](https://elm-chan.org/fsw/ff/) by ChaN: reads USB drives.
- [libretro-thumbnails](https://github.com/libretro-thumbnails/libretro-thumbnails): the box art Fetch covers
  downloads, found by the No-Intro names in [libretro-database](https://github.com/libretro/libretro-database).

## Our64, VC injects and Not64

|               | Our64                                                                                                | N64 Virtual Console inject                                                    | Not64 in vWii                                                                                     |
| ------------- | ---------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------- |
| Runs as       | A Wii U app under Aroma                                                                              | One Wii U Menu title per game, built on a PC from a Nintendo VC game (UWUVCI) | A Wii homebrew app in vWii (Wii mode)                                                             |
| Adding a game | Copy the ROM to the SD card or a USB drive                                                           | Build and install an inject for each game                                     | Copy the ROM to the SD card or a USB drive                                                        |
| Emulator      | Not64's CPU recompiler and GLideN64's graphics, with a backend for the Wii U's GPU                   | Nintendo's own, tuned for the games Nintendo released; others often need a per-game config file | Not64                                                                              |
| Controllers   | GamePad, Pro Controller, Classic Controller, Wii Remote with or without a Nunchuk; up to 4 players   | GamePad, Pro Controller, Classic Controller                                   | Wii Remote with a Nunchuk, Classic Controller, GameCube controller; the GamePad is only a screen |
| Paks          | Controller Pak, Rumble Pak, Transfer Pak                                                             | No Controller Pak                                                             | Controller Pak, Rumble Pak                                                                        |
| Save states   | Save states, plus an autosave you resume from                                                        | One restore point                                                             | Save states                                                                                       |
| Picture       | 480p, 720p or the N64's own resolution, for all games or per game; Scanlines and CRT filters; TV and GamePad at once | TV and GamePad                                                                | Up to 480p (Wii mode)                                                                             |
| Updates       | Settings > Update, over Wi-Fi                                                                        | None: each inject keeps the emulator of its base game                         | Not64's own releases                                                                              |

## What you need

- A Wii U with [Aroma](https://aroma.foryour.cafe/) installed.
- An SD card.
- Your own N64 game files (`.z64`, `.n64`, `.v64`, or any of them in a `.zip`). Our64 comes with no games.

## Install

1. Download the latest zip from [Releases](../../releases).
2. Copy its `wiiu` folder to the root of the SD card.
3. Copy your games into `sd:/wiiu/our64/roms`, the default ROM folder. To use another folder instead, on the
   SD card or on a FAT32 or exFAT USB drive, choose it in Settings > Games > ROM folder. A `.zip` holds one
   game: Our64 plays the first `.z64`, `.n64` or `.v64` inside it, unpacked as it loads. Zips with a password,
   or packed some way other than Deflate or Store, show OUR-0107.
4. Start Our64 from the Wii U Menu.

## Updating

Our64 updates itself over Wi-Fi: **Settings > Update**. When a new version is out, Our ROMs asks once and the
Update row in Settings says so.

- **Update to x.y.z:** downloads the new version (about 5 MB), checks it, and restarts Our64. Your games,
  saves and settings stay as they are. Not available while a game is loaded: exit the game first.
- **Release notes:** what the newest version changes.
- **Include shaders:** this update also takes the release's pre-built shaders, which make games start
  smoother. They take minutes, so Our64 asks first and says about how long. They are merged with the shaders
  already on the card. Greyed when the release has no shaders your card lacks.
- **Check automatically:** On by default: Our64 looks for a new version when it starts. Off, it only looks
  when you choose Check for updates.

Our64 asks GitHub for its latest release and downloads from there, nothing else. You can always update by
hand instead: copy the `wiiu` folder of a new zip over the old one.

## USB drives

- ROMs can be on a USB drive, but Our64 never writes to an external USB. Saves, save states and covers always stay on the SD card.
- Drives formatted for the Wii U can't hold ROMs.

### ISFShax and stroopwafel: one drive split into FAT32 + Wii U partitions

Not supported with `5usbpart.ipx`. That plugin shows homebrew only the drive's Wii U partition, so Our64 can't
reach the FAT32 partition and says "USB drive 1: no FAT32 or exFAT partition".

Use the plugin's SD build, `5upartsd.ipx`, instead. It makes the FAT32 partition the SD card, and Our64 reads it
as the SD card. Stroopwafel then has to be installed to the SLC, not the SD card (see the
[Wafel guide](https://wafel.xyz/guide/WafelInstaller.html)).

## Playing

- **Controllers:** GamePad, Pro Controller, Classic Controller, Wii Remote with or without a Nunchuk.
  Up to 4 players. Pair controllers in the Wii U Menu before starting Our64.
- **Resume:** Our64 keeps an autosave of where you stopped and offers it the next time you start the game.
  Turn it off in Settings > Games > Auto-Resume.
- **Paks:** Controller Pak, Rumble Pak and Transfer Pak. The Transfer Pak reads Game Boy saves from
  RetroArch's save folders, VBA GX's save folder and Game Boy Virtual Console games installed on the
  Wii U.

Files Our64 writes, all under `sd:/wiiu/our64`:

| Folder           | Holds                                             |
| ---------------- | ------------------------------------------------- |
| `saves/`         | in-game saves (cartridge saves, Controller Paks)  |
| `states/`        | save states and the autosave                      |
| `config/`        | settings, button mappings and which cheats are on |
| `cheats/`        | your own cheat codes, one file per game           |
| `art/`           | covers (Fetch covers); `art/custom/` your own     |
| `trash/`         | ROMs deleted in This Game's Settings              |
| `player-log.txt` | which games ran and how, errors, crashes          |

Error screens show a code such as `OUR-0104`. What each one means and how to fix it:
[docs/errors.md](docs/errors.md).

## Picture

Settings > Picture:

- **Screen mode:** TV only, TV + GamePad or GamePad only. The prompt at each start begins on this choice.
- **Shape:** 4:3, the games' own shape, or 16:9, stretched to fill a wide TV.
- **Speed display:** On shows the game's speed over the picture, as a percentage of a real N64's. Off by default.
- **Filter:** Off, Scanlines, CRT or CRT Curved, on the TV and the GamePad. A filter also enlarges the picture
  by 3% a side, as a tube TV did, which hides the black borders most games leave around it.
- **Resolution:** Native, 480p (the default) or 720p for every game without its own. 720p is sharper on a TV,
  but many games slow down or stutter with it, so it asks first. The Speed display shows how a game copes.
  Native draws at the N64's own resolution, most often 320x240, and enlarges the picture after: some games
  look right only this way. A running game keeps its resolution until it starts again.

## Games

Settings > Games:

- **ROM folder:** where we find your games: `sd:/wiiu/our64/roms` unless you choose another.
- **Fetch covers:** downloads box art over Wi-Fi for games without any.
- **Auto-Resume:** On, the default, saves where you stop and picks up there next time. Off, every game
  starts at its title screen and no autosave is written. Turning it off deletes every game's autosave;
  save states stay.
- **Start-up ROM Category:** the category shown when Our64 starts: All, Recent or Favorites. Recent opens only
  when the last game played is in it, Favorites only when you have favorites; otherwise All.

Titles come from the ROMs' file names, without the region and dump tags, so a ROM hack shows under its own
name. The magnifier at the start of the letter bar searches titles and file names.

## This Game's Settings

Each game has its own settings: press X on it in Our ROMs (Game Settings), or pause the game and choose
This Game's Settings.

- **Picture:** this game's own Screen mode, Shape, Speed display, Filter and Resolution. Default follows Settings >
  Picture. Changing a running game's Resolution restarts it. Some games can draw in 16:9 with a widescreen cheat:
  This Game's Settings > Picture > Shape > 16:9 widescreen cheat, or the game's Widescreen 16:9 cheat.
- **Fixes:** for a ROM hack. Our64 finds a game's fixes by its ROM header, which a hack often changes, so
  a hack can miss the fixes of the game it is made from (Rumble Pak, picture fixes, save size, speed). Auto
  finds that game for some hacks (GoldenEye X, Goldfinger 64, hacks that keep their game's code) and never
  changes a retail game. None uses the ROM's own header alone, for a hack Auto gets wrong. Or pick the game
  here and the hack gets its fixes. The list holds the games most hacks are made from and the games whose
  fixes no other game has. A change in a running game restarts it.
- **Cheats:** this game's GameShark codes, as in the pause menu (see [Cheats](#cheats)). From Our ROMs it has no
  Find a new code..., which needs the game running.
- **Cover:** the fetched cover (fetched now for this game when the card has none), or a PNG image you choose from the SD card. A PNG named like the ROM file in
  `sd:/wiiu/our64/art/custom/` (`My Game.z64` or `My Game.zip` takes `My Game.png`) works too.
- **Rename:** changes the ROM file's name. Its favorite star, options, cover, codes file and cheats' On/Off go
  with it.
- **Delete:** moves the ROM to `sd:/wiiu/our64/trash/`. Its saves, save states and codes file stay.

Rename and Delete need the game closed and its ROM on the SD card.

## Cheats

Pause the game and choose Cheats, or open This Game's Settings > Cheats. The box beside the list shows the selected
cheat's full name, what it does and its choices. Press A on a cheat to switch it On or Off; on a cheat with
choices, A moves to them, A picks one and B goes back. A cheat stays On for its game until you turn it off. As the
Cheats page warns, cheats can crash the game or corrupt its saves.

- **Bundled cheats:** mupen64plus's cheat list and Our64's widescreen cheats, found by the ROM's header.
- **Widescreen 16:9:** the same setting as This Game's Settings > Picture > Shape > 16:9 widescreen cheat. Turned
  off in a running game, or in one that will resume, it gives back the game's own picture at once, or after Reset
  game for some games (the box says so).
- **Your codes:** a text file in `sd:/wiiu/our64/cheats/`, the ROM file's name with `.txt` added
  (`My Game.z64` takes `My Game.z64.txt`). With the last row selected, the box beside the list names it. Each
  cheat is a name line, then its code lines: 8 hex digits (0-9, A-F), a space, 4 hex digits. Lines starting with
  `//` or `#` are skipped. A cheat with a line Our64 can't read can't be turned on, and the Cheats page names that
  line. Codes work only on the game version they were made for. Y (minus on a Wii Remote) deletes one of your
  codes, after asking.

  An example codes file, `Legend of Zelda, The - Ocarina of Time (USA).z64.txt`:

  ```
  // Ocarina of Time (USA) 1.0
  Max heart containers
  8111A5FE 0140
  Infinite magic
  D011A609 0008
  8011A60A 0001
  8011A60C 0001
  8011A603 0060
  ```

- **GameShark button:** cheats with codes starting with 88 or 89 run only while you hold it; the list tags them
  "(GameShark button)". Set it in Settings > Controllers > Edit buttons, the GameShark button row. Hold it on any
  controller.
- **Find a new code...:** finds where the game keeps a number, such as lives or coins, and makes a code that sets
  it. It is the last row of the Cheats list in a paused game.
  1. Size: Small numbers (0-255) or Large numbers (0-65535).
  2. Start: I know the value (type the number the game shows), or Start: I don't know the value.
  3. Choose Resume, play until the number changes, pause, and open Find a new code... again. Say what happened:
     It is now... (type the new number), It went up, It went down, It changed or It stayed the same.
  4. Repeat until Show matches lists the places (50 or fewer).
  5. Choose one. Set it now changes it once, to test. Make a code: set its Value and Name, then Save code: the code
     goes into your codes file and is switched On.

## Reporting a problem

Open an [issue](../../issues/new/choose) and attach `sd:/wiiu/our64/player-log.txt` from the SD card.

---

## Building

1. Install devkitPro and its Wii U packages. On Ubuntu or Debian:
   
   ```
   sudo apt install git make curl xz-utils wget
   wget https://apt.devkitpro.org/install-devkitpro-pacman
   chmod +x install-devkitpro-pacman
   sudo ./install-devkitpro-pacman
   sudo dkp-pacman -S --needed wiiu-dev ppc-freetype ppc-libpng ppc-libjpeg-turbo ppc-bzip2 ppc-zlib wiiu-curl wiiu-mbedtls
   ```
   
   Then log out and back in, so the build can find devkitPro. On Windows, macOS or another Linux, follow [devkitPro's guide](https://devkitpro.org/wiki/Getting_Started) and install the same packages.

2. Get the code and the shader compiler, then build:
   
   ```
   git clone https://github.com/Ch0nbo/Our64.git
   cd Our64
   tools/fetch-cafeglsl.sh
   make -C player RELEASE=1
   ```
   
   `tools/fetch-cafeglsl.sh` downloads [CafeGLSL](https://github.com/Exzap/CafeGLSL) (release
   v1.0.0-rc1) and checks its hash.

3. Copy `player/release/our64.wuhb` to `sd:/wiiu/apps/`.

Not64 and GLideN64 are included in `third_party/`, each with a `VENDORED.md` saying what changed.

To test a change:

```
make -C tests                                   # tests of the portable code, on the PC
make -C player                                  # developer build: player/our64.wuhb
WIIU_HOST=<console IP> tools/deploy-player.sh   # uploads it with FTPiiU; close Our64 first
```

The other scripts in `tools/` say what they do in their first lines.

## License

Our64's own code is GPL-2.0-or-later ([LICENSE](LICENSE)). The code in `third_party/` keeps its own license: Not64 and GLideN64 are GPL-2.0, CafeGLSL is MIT, FatFs R0.16 has its own BSD-style license, and the bundled cheat list is mupen64plus's mupencheat.txt (GPL-2.0-or-later). Our64's own widescreen cheats (`third_party/mupencheat/our64cheat.txt`) are the 16:9 entries of Project64's enhancement files (`Config/Enhancements` of Project64 develop 0cb25d1130, GPL-2.0). The updater links devkitPro's builds of curl (the curl license) and Mbed TLS (Apache-2.0 or GPL-2.0-or-later), and includes Mozilla's root certificates as extracted by the curl project (MPL-2.0).

## History

This repository starts at the first public release. Development before it happened in a private repository.
