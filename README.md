# DLeveryMaps

**English** · [Français](README.fr.md) · [Español](README.es.md)

A BakkesMod plugin for Rocket League that downloads the maps of
[modifyapp.com](https://modifyapp.com/rocket-league/maps) and installs each one in its own
folder of the game's `mods` folder, where the Workshop Map Loader finds it.

**Install it from modifyapp.com: [modifyapp.com/rocket-league/plugins/933](https://modifyapp.com/rocket-league/plugins/933)** (plugin ID `933`)

Website: **[DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com)**

By **WeConnected** · [www.aidellm.com](https://www.aidellm.com)

[![DLeveryMaps in Rocket League](Website/assets/plugin1.jpg)](https://dleverymaps.aidellm.com)

*DLeveryMaps in game: press **F4**, click **Download next 50 maps**, then click **Play** next to a map in **My maps**.*

[![DLeveryMaps in Rocket League: Settings and all maps on the site](Website/assets/plugin2.jpg)](https://dleverymaps.aidellm.com)

*The Settings tab, and **All maps on the site** with the right-click menu.*

## Features

- One button, **Download next 50 maps**: gets the next maps in the order you choose (most downloaded, top rated, newest, name, size or creator), up to 50 a day. Maps with an update come first.
- **See them first** in **Get new maps**: the next 50 are checked. Uncheck the ones you don't want, check the ones you want.
- **Just one map?** Click **Download** next to it, or paste its modifyapp.com link in **Download one map** (console: `dlm_download <link>`).
- Run it again later: maps you already have are skipped, and maps changed on the site are updated.
- Finds the `mods` folder on its own (Workshop Map Loader setting, Steam or Epic install), or you choose it with **Browse...**.
- Avoids the "Ambiguous package name" popup: a map whose package name is already used is not installed, and extra copies are moved out of the game.
- **My maps**: every map in your mods folder with its preview picture. **Click Play (or double-click a map) to play it in freeplay.** Sort them by rating, downloads, most played, favorites, creator, date, size or name.
- **Cards or List**: see your maps as big picture cards or as a compact list (button at the top right of the map list).
- **F4 opens DLeveryMaps** anywhere in game. Change the key (or turn it off) in the **Bind** section.
- Click a map's link to copy it for a friend (a bubble confirms it). A **Creator** column shows who made each map.
- **Favorites**: click the star next to a map (or right-click it) and find it in the **Favorites** tab.
- Right-click a map to share it, or **Delete & blacklist** it in one click when it crashes or you don't like it.
- **Show all maps on the site**: every map on modifyapp.com with its picture, author, rating, downloads, version, size and status.
- **Delete selected** removes the maps you don't want and blacklists them, so they are never downloaded again.
- You can keep playing while it downloads. **Stop** cancels cleanly.

## Install

### Recommended: from modifyapp.com

1. Start **BakkesMod** (and Rocket League, if you like).
2. Open the [DLeveryMaps page on modifyapp.com](https://modifyapp.com/rocket-league/plugins/933) and click **Install**. If your browser asks to open BakkesMod, allow it.
3. Or, in game: press **F2**, go to **Plugins > Plugin Manager**, enter the plugin ID `933` and click **Install**.
4. Press **F4** (or **F2** > **Plugins > DLeveryMaps**) and click **Download next 50 maps**.

BakkesMod keeps the plugin up to date for you.

### Other ways

By hand:

1. Close Rocket League.
2. Copy `DLeveryMaps.dll` into `%APPDATA%\bakkesmod\bakkesmod\plugins`.
3. Add this line to `%APPDATA%\bakkesmod\bakkesmod\cfg\plugins.cfg`:

       plugin load dleverymaps

4. Start Rocket League with BakkesMod, press **F2** and open **Plugins > DLeveryMaps**.

`DLeveryMaps.dll` is attached to each [release](../../releases).

Optional: if you can't use modifyapp.com, `DLeveryMaps_Setup.exe` (on the [releases](../../releases) page)
copies the plugin into BakkesMod and turns it on for you.

## Use

1. Check the **Install folder** (`...\rocketleague\TAGame\CookedPCConsole\mods`).
2. Press **Download next 50 maps**.

Console commands: `dlm_scan`, `dlm_download_all`, `dlm_fix_duplicates`, `dlm_delete_duplicates`, `dlm_stop`,
`dlm_delete <id> ...` (delete and blacklist), `dlm_blacklist <id> ...`, `dlm_unblacklist <id> ...`. The id is the number in
the link you get from a map's right-click menu (**Share: copy the map's link**): `modifyapp.com/rocket-league/maps/<id>`.
The older bakkesplugins.com numbers work too.

### Your maps

**My maps** lists every map in your mods folder, even ones you added yourself, with its preview picture
(from modifyapp.com, or a picture inside the map's folder). Titles and creators come from the map list.

- Click **Play**, or **double-click** a map, to play it in freeplay (BakkesMod's `load_workshop`). Leave online matches first.
- **Sort by** orders them by name, rating, downloads, most played, favorites, creator, date or size; click the same button again to reverse it.
  **Most played** counts the times you started a map from DLeveryMaps.
- Columns: picture, **Play**, **Map**, **Rating**, **Downloads**, **Played**, **Map file** (the real `.upk`/`.udk` name, e.g. `LethMinigolf3Final.upk`),
  **Creator**, **Date**, **Size** and **Link**. The map file name is often easier to find with **Search** than the site title; click it to copy it. Click the link to copy it: a small bubble
  says "Link copied!", ready to paste to a friend. Creators come from modifyapp.com (read with the map list and kept).
- Click the **star** to add a map to your favorites. The **Favorites** tab lists only those maps
  (saved in `data\DLeveryMaps\favorites.txt`).
- Click to select, Ctrl-click to add one, Shift-click for a range. **Add to favorites** works on the selection too.
- Right-click: **Play in freeplay**, **Add to favorites**, **Share: copy the map's link**, **Copy the direct download link**,
  **Open on modifyapp.com**, **Open its folder**, **Delete & blacklist**, **Delete...**, **Blacklist**.

When a map crashes or you don't like it: right-click it > **Delete & blacklist**. It is deleted at once and never downloaded again.

### The map list is not live

DLeveryMaps reads its own copy of the maps on modifyapp.com, and we update it from time to time. New maps, new versions, ratings and
download counts can take a while to show up. **Refresh list** gets our latest copy; hover **Info** to see its date. For the very newest maps, look on
[modifyapp.com](https://modifyapp.com/rocket-league/maps).

### Get new maps

**Get new maps** lists every map you can get, with the next 50 checked, in the order chosen with **Sort by**. Uncheck the maps you
don't want, check others, then click **Download next 50 maps**. **Refresh list** opens it. The `.upk` name shows once a map is downloaded.

### All maps on the site

Every map on the site is listed with its preview picture (turn **Pictures** off for a compact list).
Hover a picture to see it bigger. **Search** finds maps by name or author, and **Show** filters the list:
all maps, installed, not installed, blacklisted, problems (failed, no download, duplicates), or updates.
Each map shows its rating, its number of downloads and its version. **Sort by** orders the list
by **Downloads**, **Rating**, **Date**, **Name**, **Size** or **Creator**; click the same button again to reverse it. **Download next 50 maps** follows
this order too. **Double-click a map to download it**, or select maps and click **Download selected**.
After the first scan the list is saved, so it shows right away the next time; it is refreshed when the plugin loads, or with **Refresh list**.

### Delete and blacklist

Click maps to select them (Shift-click selects a range, **Select shown** selects everything the filter shows), then:

- **Delete selected...** deletes their folders from the mods folder. With **Blacklist them** ticked (the default),
  **Download next 50 maps** never downloads them again.
- **Blacklist selected** keeps the files but stops downloads and updates of those maps.
- **Remove from blacklist** lets the next download bring them back.

Right-click a map for the same actions, its page on modifyapp.com, or its folder. A map you are playing on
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

- bakkesplugins.com moved to [modifyapp.com](https://modifyapp.com) in December 2026. Version 1.7.0 or later is needed to read the new site. Maps installed before the move are recognized and not downloaded again, and your favorites and blacklist are kept.
- The map list is one small file on DLeveryMaps.aidellm.com, refreshed regularly from modifyapp.com's public API. The plugin itself asks modifyapp.com only for the map files and preview pictures, up to 50 maps a day, and waits when the site asks it to.
- An update is detected from the map's file, not its version number, so a new file is noticed even when the creator kept the same version.
- The full set takes about 45 GB of disk space once installed (December 2026).
- Some maps on the site have no download file, and a few links are dead (HTTP 404). The plugin lists both.
- Installed maps are recorded in `<mods>\.dleverymaps.tsv`.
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

- From modifyapp.com: press **F2**, go to **Plugins > Plugin Manager** and uninstall DLeveryMaps. Your maps stay in the mods folder.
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
| `list/` | `update-list.bat`, which makes the map list (`maps.json`). See [list/README.md](list/README.md) |
| `Website/` | The site at [DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com). See [Website/README.txt](Website/README.txt) |

`exe\build-downloads.bat` builds the plugin, the installer and the zip into `Website\downloads\`.
Those built files are not in git; they are attached to each [release](../../releases).

## License

MIT. See [LICENSE](LICENSE). Dear ImGui (`external/imgui`) is MIT-licensed by Omar Cornut.
Maps are made by their authors and hosted on modifyapp.com. DLeveryMaps only downloads them.
