# DLeveryMaps

A BakkesMod plugin for Rocket League that downloads every map on
[bakkesplugins.com/maps](https://bakkesplugins.com/maps) and installs each one in its own
folder of the game's `mods` folder, where the Workshop Map Loader finds it.

Website: **[DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com)**

By **WeConnected** · [www.aidellm.com](https://www.aidellm.com)

## Features

- One button, **Download all maps**: reads the whole map list, then downloads and extracts every map, 3 at a time by default.
- Run it again later: maps you already have are skipped, and maps changed on the site are updated.
- Finds the `mods` folder on its own (Workshop Map Loader setting, Steam or Epic install), or you choose it with **Browse...**.
- Avoids the "Ambiguous package name" popup: a map whose package name is already used is not installed, and extra copies are moved out of the game.
- A list of every map with its preview picture, author, size on disk and status. Search it, or show only installed, missing, blacklisted or problem maps.
- **Delete selected** removes the maps you don't want and blacklists them, so they are never downloaded again.
- You can keep playing while it downloads. **Stop** cancels cleanly.

## Install

1. Close Rocket League.
2. Copy `DLeveryMaps.dll` into `%APPDATA%\bakkesmod\bakkesmod\plugins`.
3. Add this line to `%APPDATA%\bakkesmod\bakkesmod\cfg\plugins.cfg`:

       plugin load dleverymaps

4. Start Rocket League with BakkesMod, press **F2** and open **Plugins > DLeveryMaps**.

`DLeveryMaps.dll` is attached to each [release](../../releases). An installer is available at
[DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com).

## Use

1. Check the **Install folder** (`...\rocketleague\TAGame\CookedPCConsole\mods`).
2. Press **Download all maps**.

Console commands: `dlm_scan`, `dlm_download_all`, `dlm_fix_duplicates`, `dlm_delete_duplicates`, `dlm_stop`,
`dlm_delete <id> ...` (delete and blacklist), `dlm_blacklist <id> ...`, `dlm_unblacklist <id> ...`. The id is the number in
the map's address, `bakkesplugins.com/maps/<id>`.

### The map list

Every map on the site is listed with its preview picture (turn **Pictures** off for a compact list).
Hover a picture to see it bigger. **Search** finds maps by name or author, and **Show** filters the list:
all maps, installed, not installed, blacklisted, or problems (failed, no download, duplicates).
After the first scan the list is saved, so it shows right away the next time; **Scan site** refreshes it.

### Delete and blacklist

Click maps to select them (Shift-click selects a range, **Select shown** selects everything the filter shows), then:

- **Delete selected...** deletes their folders from the mods folder. With **Blacklist them** ticked (the default),
  **Download all maps** never downloads them again.
- **Blacklist selected** keeps the files but stops downloads and updates of those maps.
- **Remove from blacklist** lets the next download bring them back.

Right-click a map for the same actions, its page on bakkesplugins.com, or its folder. A map you are playing on
cannot be deleted until you leave it. The blacklist is `%APPDATA%\bakkesmod\bakkesmod\data\DLeveryMaps\blacklist.txt`
(one `id<TAB>title` per line).

### Duplicate maps

Rocket League indexes every package under `CookedPCConsole`. Two files with the same name make it
show an "Ambiguous package name" popup at startup, and several maps on the site are re-uploads of the
same file. DLeveryMaps never installs a map whose package name is already used, by another map or by
the game itself; it lists that map as "Duplicate (skipped)". On load, after each download, or when you press **Fix duplicates**, it moves extra copies to
`<rocketleague>\DLeveryMaps_duplicates`. It keeps folders you added yourself first, then the oldest upload.
**Delete duplicates...** (or `dlm_delete_duplicates`) removes them for good.

### Notes

- The full set is about 18.6 GB of zips (December 2026), more once extracted.
- Some maps on the site have no download file, and a few links are dead (HTTP 404). The plugin lists both.
- Installed maps are recorded in `<mods>\.dleverymaps.tsv`. If that file is missing, DLeveryMaps reads `.bakkesallmaps.tsv` from the older BakkesAllMaps plugin, so those maps are not downloaded again.
- Settings: `%APPDATA%\bakkesmod\bakkesmod\data\DLeveryMaps\settings.txt`. The same folder holds `blacklist.txt`,
  the saved map list (`maps.tsv`) and the preview pictures (`pictures\`, a few KB each).

## Build

You need the Visual Studio 2022 C++ build tools, CMake and the BakkesMod SDK. Installing BakkesMod
puts the SDK in `%APPDATA%\bakkesmod\bakkesmod\bakkesmodsdk`; you can also use a clone of
[BakkesModSDK](https://github.com/bakkesmodorg/BakkesModSDK). Run these commands in an
**x64 Native Tools Command Prompt for VS 2022**:

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=cl
    cmake --build build

To use another SDK folder, add `-DBAKKESMOD_SDK=<path>`. The output is `build\DLeveryMaps.dll`.
`external/imgui` is the BakkesMod SDK's `imgui_bm.zip`.

## Repository layout

| Folder | What it is |
|---|---|
| `src/`, `CMakeLists.txt`, `external/imgui/` | The plugin |
| `exe/` | `DLeveryMaps_Setup.exe`, the Windows installer: sources and `build-downloads.bat`. See [exe/README.md](exe/README.md) |
| `Website/` | The site at [DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com). See [Website/README.txt](Website/README.txt) |

`exe\build-downloads.bat` builds the plugin, the installer and the zip into `Website\downloads\`.
Those built files are not in git; they are attached to each [release](../../releases).

## License

MIT. See [LICENSE](LICENSE). Dear ImGui (`external/imgui`) is MIT-licensed by Omar Cornut.
Maps are made by their authors and hosted on bakkesplugins.com. DLeveryMaps only downloads them.
