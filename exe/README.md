# DLeveryMaps Setup (the .exe installer)

`DLeveryMaps_Setup.exe` is a small Windows installer with the plugin DLL inside. It:

- finds the Rocket League `mods` folder (you can change it),
- copies `DLeveryMaps.dll` into `%APPDATA%\bakkesmod\bakkesmod\plugins`,
- adds `plugin load dleverymaps` to `cfg\plugins.cfg`,
- saves the chosen mods folder in `bakkesmod\data\DLeveryMaps\settings.txt` (`install_path=`).

- removes the old BakkesAllMaps plugin (DLeveryMaps replaces it),
- keeps a copy of itself in `%LOCALAPPDATA%\Programs\DLeveryMaps` and lists DLeveryMaps in Windows'
  **Installed apps** (per user, `HKCU\...\Uninstall\DLeveryMaps`, no admin needed).

Run it again to update in place.

## Uninstall

**Uninstall...** in the setup window, `DLeveryMaps_Setup.exe /uninstall`, or **Settings > Apps > Installed apps >
DLeveryMaps > Uninstall**. It asks first, then removes the DLL, the `plugin load dleverymaps` line, the
`data\DLeveryMaps` folder (settings, blacklist, pictures), the Installed apps entry and the kept copy of the setup.
A checkbox also deletes the maps the plugin downloaded: only the folders its install record (`.dleverymaps.tsv`)
lists, plus `<rocketleague>\DLeveryMaps_duplicates`. Maps you added yourself are never touched.

## Files

| File | What it is |
|---|---|
| `Setup.cpp` | The installer (Win32, no framework) |
| `Setup.rc`, `resource.h` | Resources: icon, manifest, version info, and the plugin DLL embedded as `RCDATA` |
| `setup.manifest` | Common controls v6, DPI awareness, runs as the user (no admin) |
| `app.ico`, `app_preview.png` | The icon, drawn by `make_icon.py` (Python + Pillow) |
| `INSTALL.txt` | Manual install note shipped in `DLeveryMaps.zip` |
| `build-downloads.bat` | Builds everything below |

## Build

Needs the Visual Studio 2022 C++ build tools (with CMake) and the BakkesMod SDK (see the main README).

    exe\build-downloads.bat

It builds, into `Website\downloads\`:

1. `DLeveryMaps.dll`: the plugin, from this repository (CMake + Ninja, Release).
2. `DLeveryMaps_Setup.exe`: `Setup.rc` embeds that same DLL, so build the plugin first (the script does).
3. `DLeveryMaps.zip`: the DLL + `INSTALL.txt`.

Intermediate files go to `exe\obj\`. The built files are not kept in git: they are attached to each
[GitHub release](https://github.com/CtrlAiDel/DLeveryMaps/releases) and uploaded with the website.

To redraw the icon: `python make_icon.py app.ico` (writes `app.ico` and `app_preview.png`).

## Version

Bump it in `Setup.rc` (`FILEVERSION`, `PRODUCTVERSION`, `FileVersion`, `ProductVersion`), in the footer text
of `Setup.cpp` ("Version 1.3"), `kVersion` in `Setup.cpp`, and `plugin_version` in `src\DLeveryMaps.h`.

The installer is unsigned, so Windows SmartScreen may warn about it ("More info > Run anyway").
