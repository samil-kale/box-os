# TODO

- gpsp hangs on exit with a ~12 MB zipped ROM: retest since the update to `5819380`
- gambatte: revisit the default options (`third-party/picoarch/source/overrides/`)
- `CamOS` and `MI_ERR` errors in the MiniUI and picoarch logs: likely libmsettings and SDL both restoring the volume, log around them to find the source
- `say` ignores blank lines at the end of its message
- `show`, `confirm`, `say` and Files.pak keep the device from sleeping
