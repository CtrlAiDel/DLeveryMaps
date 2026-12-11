# DLeveryMaps

**English** · [Français](README.fr.md) · [Español](README.es.md)

A BakkesMod plugin for Rocket League that downloads every map on
[bakkesplugins.com/maps](https://bakkesplugins.com/maps) and installs each one in its own
folder of the game's `mods` folder, where the Workshop Map Loader finds it.

**Install it from bakkesplugins.com: [bakkesplugins.com/plugin/933](https://bakkesplugins.com/plugin/933)** (plugin ID `933`)

Website: **[DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com)**

By **WeConnected** · [www.aidellm.com](https://www.aidellm.com)

[![DLeveryMaps in Rocket League](Website/assets/plugin.png)](https://dleverymaps.aidellm.com)

*DLeveryMaps in game: press **F4**, click **Download all maps**, then double-click a map in **Show your maps** to play it.*

## Features

- One button, **Download all maps**: reads the whole map list, then downloads and extracts every map, 3 at a time by default (up to 10).
- Run it again later: maps you already have are skipped, and maps changed on the site are updated.
- Finds the `mods` folder on its own (Workshop Map Loader setting, Steam or Epic install), or you choose it with **Browse...**.
- Avoids the "Ambiguous package name" popup: a map whose package name is already used is not installed, and extra copies are moved out of the game.
- **Show your maps**: every map in your mods folder with its preview picture. **Double-click a map to play it in freeplay.**
- **F4 opens DLeveryMaps** anywhere in game. Change the key (or turn it off) in the **Bind** section.
- Click a map's link to copy it for a friend (a bubble confirms it). A **Creator** column shows who made each map.
- **Favorites**: click the star next to a map (or right-click it) and find it in the **Favorites** tab.
- Right-click a map to share it, or **Delete & blacklist** it in one click when it crashes or you don't like it.
- **Show all maps on the site**: every map on bakkesplugins.com with its picture, author, size on disk and status.
- **Delete selected** removes the maps you don't want and blacklists them, so they are never downloaded again.
- You can keep playing while it downloads. **Stop** cancels cleanly.

## Install

### Recommended: from bakkesplugins.com

1. Start **BakkesMod** (and Rocket League, if you like).
2. Open the [DLeveryMaps page on bakkesplugins.com](https://bakkesplugins.com/plugin/933) and click **Install**. If your browser asks to open BakkesMod, allow it.
3. Or, in game: press **F2**, go to **Plugins > Plugin Manager**, enter the plugin ID `933` and click **Install**.
4. Press **F4** (or **F2** > **Plugins > DLeveryMaps**) and click **Download all maps**.

BakkesMod keeps the plugin up to date for you.

### Other ways

By hand:

1. Close Rocket League.
2. Copy `DLeveryMaps.dll` into `%APPDATA%\bakkesmod\bakkesmod\plugins`.
3. Add this line to `%APPDATA%\bakkesmod\bakkesmod\cfg\plugins.cfg`:

       plugin load dleverymaps

4. Start Rocket League with BakkesMod, press **F2** and open **Plugins > DLeveryMaps**.

`DLeveryMaps.dll` is attached to each [release](../../releases).

Optional: if you can't use bakkesplugins.com, `DLeveryMaps_Setup.exe` (on the [releases](../../releases) page)
copies the plugin into BakkesMod and turns it on for you.

## Use

1. Check the **Install folder** (`...\rocketleague\TAGame\CookedPCConsole\mods`).
2. Press **Download all maps**.

Console commands: `dlm_scan`, `dlm_download_all`, `dlm_fix_duplicates`, `dlm_delete_duplicates`, `dlm_stop`,
`dlm_delete <id> ...` (delete and blacklist), `dlm_blacklist <id> ...`, `dlm_unblacklist <id> ...`. The id is the number in
the map's address, `bakkesplugins.com/maps/<id>`.

### Your maps

**Show your maps** lists every map in your mods folder, even ones you added yourself, with its preview picture
(from bakkesplugins.com, or a picture inside the map's folder). It works without scanning the site.

- **Double-click** a map to play it in freeplay (BakkesMod's `load_workshop`). Leave online matches first.
- Columns: picture, **Map** (with its size), **Map file** (the real `.upk`/`.udk` name, e.g. `LethMinigolf3Final.upk`),
  **Creator**, and **Link**. The map file name is often easier to find with **Search** than the site title; click it to copy it. Click the link to copy it: a small bubble
  says "Link copied!", ready to paste to a friend. Creators come from bakkesplugins.com (read in the background and kept).
- Click the **star** to add a map to your favorites. The **Favorites** tab lists only those maps
  (saved in `data\DLeveryMaps\favorites.txt`).
- Click to select, Ctrl-click to add one, Shift-click for a range. **Add to favorites** works on the selection too.
- Right-click: **Play in freeplay**, **Add to favorites**, **Share: copy the map's link**, **Copy the direct download link**,
  **Open on bakkesplugins.com**, **Open its folder**, **Delete & blacklist**, **Delete...**, **Blacklist**.

When a map crashes or you don't like it: right-click it > **Delete & blacklist**. It is deleted at once and never downloaded again.

### All maps on the site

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

## Uninstall

- From bakkesplugins.com: press **F2**, go to **Plugins > Plugin Manager** and uninstall DLeveryMaps. Your maps stay in the mods folder.
- Installed with the optional setup: **Settings > Apps > Installed apps > DLeveryMaps > Uninstall**, or run `DLeveryMaps_Setup.exe` and click **Uninstall...**
  (or `DLeveryMaps_Setup.exe /uninstall`). It removes the plugin, its `plugins.cfg` line and its settings, and can
  also delete the maps it downloaded.
- By hand: close Rocket League, delete `plugins\DLeveryMaps.dll`, remove `plugin load dleverymaps` from
  `cfg\plugins.cfg`, and delete `data\DLeveryMaps`. Your maps stay in the mods folder.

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
