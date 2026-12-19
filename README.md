<div align="center">

# box-os

**A minimal, polished OS for the Miyoo Mini Plus.**<br>
Your games stand on shelves as boxes. Pick one, play, and box-os gets out of the way.

<img src="docs/carousel.gif" width="640" alt="The box-os launcher: Mega Drive, Neo Geo and Game Gear games as 3D boxes on their shelves">

[Download](https://github.com/samil-kale/box-os/releases/latest) · [Installation](#installation) · [Systems](#supported-systems) · [Ports](#ports) · [Controls](#controls) · [Building](BUILD.md)

</div>

## What it is

box-os replaces the stock launcher of the Miyoo Mini Plus. It starts straight into your library, runs each system on its own libretro core and puts the same menu on top of every game. There is nothing to theme and nothing to set up first: copy it to the SD card, add your games, play.

It keeps the idea of [MiniUI](https://github.com/shauninman/MiniUI): fewer things, done well. On top of that it adds what is worth having on a handheld with WiFi: real box art on 3D shelves, a cover scraper and a few network tools.

## Highlights

- **Games on shelves.** One shelf per system, every game a 3D box with spine, lid and reflection, drawn in software at 60 fps. ← → browse, ↑ ↓ change the shelf, L1 / R1 jump to the previous or next letter.
- **Box art, loaded for you.** *Settings › Scraper* loads the missing covers of one system or all of them from [libretro-thumbnails](https://github.com/libretro-thumbnails) over WiFi, in the region you pick, and resizes them on the device. Your own covers go into `Roms/<system>/Imgs/`, see [COVERS.md](sdcard/COVERS.md).
- **Ports too.** The ports of Onion's Ports Collection and the N64 games of miyoo64 stand on a shelf of their own, see [Ports](#ports).
- **One menu in every game.** MENU opens Continue, Save, Load, Advanced and Quit, with eight save slots and a screenshot for each.
- **Pick up where you left off.** X in the launcher resumes a game from its last save state. Switch off during a game and box-os quicksaves and resumes it on the next start. It also quicksaves and switches off before the battery runs out.
- **Recently Played** comes first once you have played a game.
- **Sleeps on its own.** After 30 seconds without input in the launcher or a menu, or when you press POWER. Two minutes asleep and it switches off.
- **WiFi when you want it.** Join networks with the on-screen keyboard, set the clock over NTP, copy files to the SD card with the built-in FTP server, and save battery with WiFi power save.
- **Updates over WiFi.** *Settings › Update* shows when a newer release is out, downloads it and installs it on the next start.
- **Clean names.** File extensions and region tags stay hidden, arcade ROMs show their full titles.

<table>
<tr>
<td align="center" width="33%"><img src="docs/settings.gif" width="100%" alt="Settings and the list of WiFi networks"></td>
<td align="center" width="33%"><img src="docs/scraper.gif" width="100%" alt="The scraper loading the missing Mega Drive covers"></td>
<td align="center" width="33%"><img src="docs/menu.gif" width="100%" alt="The in-game menu saving to a slot"></td>
</tr>
<tr>
<td align="center"><b>Settings</b><br>WiFi, FTP, NTP, brightness, volume and the power button on one page</td>
<td align="center"><b>Scraper</b><br>Missing covers load over WiFi and the shelf fills in</td>
<td align="center"><b>In-game menu</b><br>Save states in eight slots, each with a preview</td>
</tr>
</table>

## Box art

Every game shows its cover on the box. There are two ways to get them:

- **On the device:** with WiFi on, *Settings › Scraper* loads the missing covers of one system or all of them from libretro-thumbnails, in the region you pick, already resized.
- **On your computer:** for games the scraper doesn't find, or to pick covers yourself, follow [COVERS.md](sdcard/COVERS.md). It covers where to find covers and how to name and resize them. It is written step by step, so you can also hand it to an AI agent together with your `Roms` folder and let it do the work.

## Supported systems

| System | Folder in `Roms` | Emulator |
|---|---|---|
| Game Boy | `Game Boy (GB)` | [gambatte](https://github.com/libretro/gambatte-libretro) |
| Game Boy Color | `Game Boy Color (GBC)` | [gambatte](https://github.com/libretro/gambatte-libretro) |
| Game Boy Advance | `Game Boy Advance (GBA)` | [gpSP](https://github.com/libretro/gpsp) |
| Nintendo Entertainment System | `Nintendo Entertainment System (FC)` | [FCEUmm](https://github.com/libretro/libretro-fceumm) |
| Super Nintendo | `Super Nintendo Entertainment System (SFC)` | [Supafaust](https://github.com/libretro/supafaust) |
| Sega Master System | `Sega Master System (SMS)` | [PicoDrive](https://github.com/irixxxx/picodrive) |
| Sega Game Gear | `Sega Game Gear (GG)` | [PicoDrive](https://github.com/irixxxx/picodrive) |
| Sega Genesis / Mega Drive | `Sega Genesis (MD)` | [PicoDrive](https://github.com/irixxxx/picodrive) |
| Sony PlayStation | `Sony PlayStation (PS)` | [PCSX ReARMed](https://github.com/libretro/pcsx_rearmed) |
| Arcade | `Arcade (FBA)` | [FB Alpha](https://github.com/libretro/fbalpha) |

The tag in parentheses picks the emulator, the rest of the name is yours: `Roms/Super Nintendo (SFC)` works just as well and shows as *Super Nintendo*.

BIOS files go into `Bios/<tag>`, for example `Bios/PS`. [`Bios/_checksums.md5`](sdcard/Bios/_checksums.md5) lists every file box-os knows and its checksum. Arcade ROMs larger than 50 MB load with a swap file. The first start of a big Neo Geo, CPS-3 or PGM game also writes a cache of about 100 MB to `.userdata/.fba-cache` on the card, so the next ones are much faster. The cache of a deleted game goes when another game writes its own.

## Ports

Ports are games rebuilt to run on the handheld itself instead of in an emulator. box-os starts the ones made for [Onion](https://github.com/OnionUI/Onion) and puts them on a shelf of their own after the systems, each once its files are on the card.

- **[Ports Collection](https://github.com/OnionUI/Ports-Collection):** download a port there, or the whole collection, and extract it to the root of the card. It brings its shortcut, its cover and, for the free games, everything else into `Roms/PORTS`. Ports of commercial games, such as DOOM or Quake, also need the game's own files in `Roms/PORTS/Games/<port>`, which its `_required_files.txt` lists.
- **[miyoo64](https://github.com/mr-finster/miyoo64):** copy the folders a game's zip has for Onion, `App` and `Roms`, to the root of the card, and put your ROM into `App/<game>/rom.z64` as its README describes.

The collection's RetroArch ports run in picoarch with the same in-game menu as every game, on cores box-os brings: [2048](https://github.com/libretro/libretro-2048), [Cannonball](https://github.com/libretro/cannonball), [Dinothawr](https://github.com/libretro/Dinothawr), [ECWolf](https://github.com/libretro/ecwolf), [Gong](https://github.com/libretro/gong), [Mr. Boom](https://github.com/Javanaise/mrboom-libretro), [NXEngine](https://github.com/libretro/nxengine-libretro), [PrBoom](https://github.com/libretro/libretro-prboom), [REminiscence](https://github.com/libretro/REminiscence), [TyrQuake](https://github.com/libretro/tyrquake) and [xrick](https://github.com/libretro/xrick-libretro). The other ports run on their own, without it. Ports that need Python, such as the PyGame ones, don't show up: box-os has no Python.

## Installation

1. Format a microSD card as FAT32.
2. Download the latest `box-os-<date>-<n>-base.zip` from [Releases](https://github.com/samil-kale/box-os/releases/latest).
3. Extract it to the root of the card. You get `Bios`, `Roms`, `Saves`, `miyoo354` and `COVERS.md`.
4. Copy your games into the folders in `Roms` and your BIOS files into `Bios`.
5. Put the card into the Miyoo Mini Plus and switch it on. box-os installs itself, shows *Installation complete* and starts.

**Updating:** with WiFi on, *Settings › Update* shows whether a newer release is out. A downloads it, A again restarts and installs it. Without WiFi, extract just the `miyoo354` folder of a newer release onto the card and switch on. Either way box-os shows *Updating* and replaces only itself: games, saves, BIOS files and settings stay.

## Controls

| Button | In the launcher | In a game |
|---|---|---|
| ← → | Browse the shelf | |
| ↑ ↓ | Change the shelf | |
| L1 / R1 | Previous / next letter | |
| A | Start the game | |
| X | Resume from the last save state | |
| MENU | Open or close Settings | Open the in-game menu |
| VOL− / VOL+ | Volume | Volume |
| MENU + VOL− / VOL+ | Brightness | Brightness |
| POWER | Sleep, or switch off (*Settings › Power button*) | Sleep, or quicksave and switch off |
| Hold POWER for a second | Switch off | Quicksave and switch off |

In Settings and in the in-game menu, ↑ ↓ choose a row, A changes or opens it, ← → change values and save slots, and B goes back.

## Built on

box-os stands on the work of many people:

- **[MiniUI](https://github.com/shauninman/MiniUI)** by Shaun Inman: the launcher, the in-game menu and the idea that less is more. MiniUI itself descends from [MinUI](https://github.com/shauninman/MinUI), a distillation of the Trimui Model S stock launcher.
- **[DotUI](https://github.com/Xpndable/DotUI)** by Xpndable: the port of MiniUI to the Miyoo Mini Plus.
- **[DotUI-X](https://github.com/anzz1/DotUI-X)** by anzz1: the experimental DotUI fork box-os grew out of, with anzz1's miyoomini-toolchain and the Miyoo Mini ports of SDL 1.2 and picoarch.
- **[picoarch](https://git.crowdedwood.com/picoarch)** by neonloop: the small libretro frontend that runs every game.
- **[libretro](https://www.libretro.com)** and the authors of every core listed above.
- **[Onion](https://github.com/OnionUI/Onion)** and its **[Ports Collection](https://github.com/OnionUI/Ports-Collection)**: the ports and their shortcuts. The ports' launch scripts, the libraries the native ports need and cpuclock come from the **[RedOnion](https://github.com/Amiga500/Onion)** fork.
- **[libretro-thumbnails](https://github.com/libretro-thumbnails)**: the box art the scraper loads.
- **latency_reduction** by eggs: lower audio latency on the Miyoo Mini.
- **[Mbed TLS](https://github.com/Mbed-TLS/mbedtls)** for the HTTPS of the scraper and the update, and **[MiniZip](http://www.winimage.com/zLibDll/minizip.html)** for the installer and the update.

box-os ships no games, BIOS files or box art.
