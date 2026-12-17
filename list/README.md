# The map list

The plugin reads its map list from `https://dleverymaps.aidellm.com/maps.json`. To refresh it:

1. Double-click `update-list.bat`. It writes `Website\maps.json`.
2. Upload that file to the root of the website.

The first run takes about 8 minutes. The next ones take a few seconds: only new or changed maps are read
again (`details-cache.json` remembers the others, so keep it). If a run stops halfway, start it again and it continues.

The script uses only modifyapp.com's public API, at fewer than 60 requests a minute, and waits when the site asks to.
It never downloads the maps.

| Field | What it is |
|---|---|
| `id`, `title`, `author`, `image` | The map on modifyapp.com |
| `key` | Short code in the map's address, to recognize pasted links |
| `downloads`, `rating`, `votes` | For sorting. `rating` is the average, 0 without votes |
| `version` | As typed by the creator, only shown to the player |
| `file` | Id of the newest file. The plugin offers an update when it changes. Empty when the map has no file |
| `released`, `size` | Date and size in bytes of that file |

`dailyLimit` is the number of maps a player can download per day. To change it for everyone, change `$DailyLimit` in
`update-list.ps1` (1 to 100), run it and upload the file: no new version of the plugin is needed.
