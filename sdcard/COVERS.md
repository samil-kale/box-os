# Box Art Guide

How to download and prepare cover images for your ROM collection.

## Loading covers on the device
With WiFi on, **Settings › Scraper** loads the missing covers of one system or of all systems from libretro-thumbnails. They are already resized to the sizes in step 5 below and saved to the `Imgs` folders.
- Choose the region first. It decides which box is used when a game has several.
- FBA loads only the Neo Geo boxes. Other arcade games count as not found.
- A game without a match keeps its title on the box and counts as not found. For these games, follow the steps below.
- A load first deletes the covers in the `Imgs` folders of its systems that no ROM or folder uses any more, e.g. those of deleted ROMs. A cover whose name does not match its ROM is deleted too.
- WiFi power save (**Settings › Power save**) is off while covers load and returns to its setting afterwards.

## Folder layout
- Put each image in an `Imgs` folder inside the system folder: `Roms/<System>/Imgs/<rom name>.png`. Case doesn't matter: an `imgs` folder works too.
- The image name must match the ROM file name exactly, only with `.png` instead of the ROM extension. Example: `Roms/Neo Geo/mslug.zip` → `Roms/Neo Geo/Imgs/mslug.png`.

## Where to get covers
Use the [libretro-thumbnails](https://github.com/libretro-thumbnails) repositories, one per system. Box art lives in the `Named_Boxarts` folder:

`https://raw.githubusercontent.com/libretro-thumbnails/<Repo>/master/Named_Boxarts/<Title>.png`

| System | Repo |
|---|---|
| Game Boy / Color / Advance | `Nintendo_-_Game_Boy`, `Nintendo_-_Game_Boy_Color`, `Nintendo_-_Game_Boy_Advance` |
| SNES | `Nintendo_-_Super_Nintendo_Entertainment_System` |
| Mega Drive / Genesis | `Sega_-_Mega_Drive_-_Genesis` |
| Neo Geo | `SNK_-_Neo_Geo` (home console AES boxes) |

To find other systems, search the libretro-thumbnails organization on GitHub.

**Avoid the arcade repos** (`MAME`, `FBNeo_-_Arcade_Games`). Their "boxarts" are flyers: ads, control charts and odd shapes, not covers.

## Steps
1. **Match titles.** libretro uses No-Intro names, such as `Legend of Zelda, The - A Link to the Past (Europe).png`. If your ROMs have different names, compare titles without brackets, "The" and punctuation.
   - In file names, libretro replaces `& * / : ? " < > |` with `_`.
   - Arcade ROMs use short names (`mslug`, `kof98`). Look up the full title in a DAT file, for example the FBNeo DAT in the `libretro/FBNeo` repo.
   - Some games use a different title per region (US "Sonic the Hedgehog 3" = EU "Sonic 3", US "Warsong" = JP "Langrisser"). If nothing matches, search for the regional name.
2. **Pick a region.** Region decides the box style:
   - Europe: SNES PAL boxes are landscape, Mega Drive boxes say "Mega Drive".
   - USA: Mega Drive games come as "Genesis" boxes.
   - Japan: Super Famicom boxes are tall or wide, with Japanese text.

   Choose one region and stick to it for a consistent look. Skip beta, prototype, demo, hack and compilation entries.
3. **Download.** A file of only ~30 bytes is a Git symlink. Its content is the real file name, so download that file instead.
4. **Keep the originals.** Save the full-size downloads so you can resize again later without downloading.
5. **Resize** each cover to fit inside its system's texture size. Keep the aspect ratio. A cover of exactly this size is the sharpest and loads fastest.

   | System | Cover size |
   |---|---|
   | GB, GBC, GBA, PS | 261 × 261 |
   | FC | 183 × 261 |
   | FBA | 201 × 274 |
   | MD | 187 × 261 |
   | SMS | 185 × 261 |
   | GG | 186 × 261 |
   | SFC | 276 × 193 |
   | all others | 196 × 261 |

   Example for one system folder:
   ```
   magick mogrify -filter Lanczos -resize "187x261" *.png
   ```
   - Run it on a copy: `mogrify` overwrites the files.
   - Never upscale small images, they turn blocky. Look for a larger source instead.
   - A cover with a different shape than the others shows as a narrower or lower box.
6. **Check.** Look over all covers at once, for example as a contact sheet or a thumbnail view. Wrong matches, flyers and regional outliers stand out quickly.

## Adding more later
- **New ROMs:** download only the missing covers (steps 1–5) and leave existing images alone.
- **Homebrew or no match:** use your own image and resize it the same way. ImageMagick reads WebP and JPG directly.
