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

Console commands: `dlm_scan`, `dlm_download_all`, `dlm_fix_duplicates`, `dlm_delete_duplicates`, `dlm_stop`.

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
- Settings: `%APPDATA%\bakkesmod\bakkesmod\data\DLeveryMaps\settings.txt`.

## Build

You need the Visual Studio 2022 C++ build tools, CMake and the BakkesMod SDK. Installing BakkesMod
puts the SDK in `%APPDATA%\bakkesmod\bakkesmod\bakkesmodsdk`; you can also use a clone of
[BakkesModSDK](https://github.com/bakkesmodorg/BakkesModSDK). Run these commands in an
**x64 Native Tools Command Prompt for VS 2022**:

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=cl
    cmake --build build

To use another SDK folder, add `-DBAKKESMOD_SDK=<path>`. The output is `build\DLeveryMaps.dll`.
`external/imgui` is the BakkesMod SDK's `imgui_bm.zip`.

## License

MIT. See [LICENSE](LICENSE). Dear ImGui (`external/imgui`) is MIT-licensed by Omar Cornut.
Maps are made by their authors and hosted on bakkesplugins.com. DLeveryMaps only downloads them.
