DLeveryMaps website - By WeConnected (www.aidellm.com)
Address: https://DLeveryMaps.aidellm.com

Upload this whole Website folder to the web root of DLeveryMaps.aidellm.com. index.html is the page.

  index.html, favicon.ico, assets\   the site
  maps.json                           the map list the plugin reads
  downloads\DLeveryMaps_Setup.exe     installer (plugin embedded)
  downloads\DLeveryMaps.zip           plugins\DLeveryMaps.dll
  downloads\DLeveryMaps.dll           plain plugin (the web host blocks .dll files: the page links to the GitHub release)

maps.json is not in git. Make it with ..\list\update-list.bat, then upload it to the web root.
To refresh the list later, upload that one file again.

The downloads folder is not in git. Build it with ..\exe\build-downloads.bat (see ..\exe\README.md),
or take the three files from the latest GitHub release.
