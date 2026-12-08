# TODO

- gpsp hangs on exit with a ~12 MB zipped ROM: retest since the update to `5819380`
- gambatte: revisit the default options (`vendor/picoarch/source/overrides/`)
- `CamOS` and `MI_ERR` errors in the MiniUI and picoarch logs: likely libmsettings and SDL both restoring the volume, log around them to find the source
- FBA ROMs over 50 MB: retest that "Large ROM detected!" stays until the game's first frame (`SDL_FBCON_DONT_CLEAR` in `FBA.pak/launch.sh`)
- FBA ROMs over 50 MB start slowly: measure where the time goes, with `/proc/uptime` at each step of `FBA.pak/launch.sh`, `MemAvailable`, `SwapFree` and `pswpin`/`pswpout` every second, and picoarch's time before and after `core_load_content` and at the first frame
- zram instead of the swap file on the SD card, if the measurement shows the swap takes most of the time: the stock kernel 4.9.84 has no zram, try building `zsmalloc.ko` and `zram.ko` against github.com/shixmzh/ssd202d-kernel-4.9 (module ABI notes: github.com/kvnshroom/miyoo-mini-plus-linux)
