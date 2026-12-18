# DLeveryMaps

[English](README.md) · **Français** · [Español](README.es.md)

Un plugin BakkesMod pour Rocket League qui télécharge les maps de
[modifyapp.com](https://modifyapp.com/rocket-league/maps) et installe chacune dans son propre
dossier du dossier `mods` du jeu, là où le Workshop Map Loader les trouve.

**Installez-le depuis modifyapp.com : [modifyapp.com/rocket-league/plugins/933](https://modifyapp.com/rocket-league/plugins/933)** (ID du plugin `933`)

Site web : **[DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com)**

Par **WeConnected** · [www.aidellm.com](https://www.aidellm.com)

[![DLeveryMaps dans Rocket League](Website/assets/plugin1.jpg)](https://dleverymaps.aidellm.com)

*DLeveryMaps en jeu : appuyez sur **F4**, cliquez sur **Download next 50 maps**, puis cliquez sur **Play** à côté d'une map dans **My maps**.*

[![DLeveryMaps dans Rocket League : réglages et toutes les maps du site](Website/assets/plugin2.jpg)](https://dleverymaps.aidellm.com)

*L'onglet Settings, et **All maps on the site** avec le menu du clic droit.*

> Le plugin est en anglais : les noms des boutons sont donc laissés en anglais ci-dessous.

## Fonctionnalités

- Un seul bouton, **Download next 50 maps** : télécharge les maps suivantes dans l'ordre choisi (plus téléchargées, mieux notées, plus récentes, nom, taille ou créateur), jusqu'à 50 par jour. Les maps qui ont une mise à jour passent en premier.
- **Voyez-les d'abord** dans **Get new maps** : les 50 prochaines sont cochées. Décochez celles que vous ne voulez pas, cochez celles que vous voulez.
- **Une seule map ?** Cliquez sur **Download** à côté d'elle, ou collez son lien modifyapp.com dans **Download one map** (console : `dlm_download <lien>`).
- Relancez-le plus tard : les maps que vous avez déjà sont ignorées, et celles modifiées sur le site sont mises à jour.
- Trouve le dossier `mods` tout seul (réglage du Workshop Map Loader, installation Steam ou Epic), ou vous le choisissez avec **Browse...**.
- Évite le message « Ambiguous package name » : une map dont le nom de package est déjà utilisé n'est pas installée, et les copies en trop sont sorties du jeu.
- **My maps** : toutes les maps de votre dossier mods avec leur image d'aperçu. **Cliquez sur Play (ou double-cliquez sur une map) pour y jouer en partie libre (freeplay).** Triez-les par note, téléchargements, plus jouées, favoris, créateur, date, taille ou nom.
- **Cards ou List** : affichez vos maps en grandes cartes avec image ou en liste compacte (bouton en haut à droite de la liste).
- **F4 ouvre DLeveryMaps** partout en jeu. Changez la touche (ou désactivez-la) dans la section **Bind**.
- Cliquez sur le lien d'une map pour le copier et l'envoyer à un ami (une bulle le confirme). Une colonne **Creator** indique qui a créé chaque map.
- **Favoris** : cliquez sur l'étoile à côté d'une map (ou clic droit) et retrouvez-la dans l'onglet **Favorites**.
- Clic droit sur une map pour la partager, ou **Delete & blacklist** pour la supprimer et la mettre sur liste noire en un clic.
- **Show all maps on the site** : toutes les maps de modifyapp.com avec leur image, leur auteur, leur note, leurs téléchargements, leur version, leur taille et leur état.
- **Delete selected** supprime les maps dont vous ne voulez pas et les met sur liste noire : elles ne seront plus jamais téléchargées.
- Vous pouvez continuer à jouer pendant le téléchargement. **Stop** annule proprement.

## Installation

### Recommandé : depuis modifyapp.com

1. Lancez **BakkesMod** (et Rocket League si vous voulez).
2. Ouvrez la [page de DLeveryMaps sur modifyapp.com](https://modifyapp.com/rocket-league/plugins/933) et cliquez sur **Install**. Si le navigateur demande d'ouvrir BakkesMod, acceptez.
3. Ou, en jeu : appuyez sur **F2**, allez dans **Plugins > Plugin Manager**, entrez l'ID du plugin `933` et cliquez sur **Install**.
4. Appuyez sur **F4** (ou **F2** > **Plugins > DLeveryMaps**) et cliquez sur **Download next 50 maps**.

BakkesMod garde le plugin à jour pour vous.

### Autres méthodes

À la main :

1. Fermez Rocket League.
2. Copiez `DLeveryMaps.dll` dans `%APPDATA%\bakkesmod\bakkesmod\plugins`.
3. Ajoutez cette ligne à `%APPDATA%\bakkesmod\bakkesmod\cfg\plugins.cfg` :

       plugin load dleverymaps

4. Lancez Rocket League avec BakkesMod, appuyez sur **F2** et ouvrez **Plugins > DLeveryMaps**.

`DLeveryMaps.dll` est joint à chaque [version](../../releases).

Facultatif : si vous ne pouvez pas passer par modifyapp.com, `DLeveryMaps_Setup.exe` (page des [versions](../../releases))
copie le plugin dans BakkesMod et l'active pour vous.

## Utilisation

1. Vérifiez le dossier d'installation, **Install folder** (`...\rocketleague\TAGame\CookedPCConsole\mods`).
2. Appuyez sur **Download next 50 maps**.

Commandes de la console : `dlm_scan`, `dlm_download_all`, `dlm_fix_duplicates`, `dlm_delete_duplicates`, `dlm_stop`,
`dlm_delete <id> ...` (supprimer et mettre sur liste noire), `dlm_blacklist <id> ...`, `dlm_unblacklist <id> ...`.
L'id est le numéro dans le lien copié par un clic droit sur la map (**Share: copy the map's link**) :
`modifyapp.com/rocket-league/maps/<id>`. Les anciens numéros de bakkesplugins.com marchent aussi.

### Vos maps

**My maps** liste toutes les maps de votre dossier mods, même celles que vous avez ajoutées vous-même, avec
leur image d'aperçu (celle de modifyapp.com, ou une image dans le dossier de la map). Les titres et les créateurs viennent de la liste des maps.

- Cliquez sur **Play**, ou **double-cliquez** sur une map, pour y jouer en partie libre (commande `load_workshop` de BakkesMod). Quittez d'abord les parties en ligne.
- **Sort by** les trie par nom, note, téléchargements, plus jouées, favoris, créateur, date ou taille ; recliquez sur le même bouton pour inverser l'ordre.
  **Most played** compte les fois où vous avez lancé une map depuis DLeveryMaps.
- Colonnes : image, **Play**, **Map**, **Rating** (note), **Downloads** (téléchargements), **Played** (fois jouée), **Map file** (le vrai nom du fichier `.upk`/`.udk`, ex. `LethMinigolf3Final.upk`),
  **Creator** (créateur), **Date**, **Size** (taille) et **Link** (lien). Le nom du fichier est souvent plus facile à trouver avec **Search** que le titre du site ; cliquez dessus pour le copier. Cliquez sur le lien pour le copier :
  une petite bulle affiche « Link copied! », prêt à coller pour un ami. Les créateurs viennent de modifyapp.com.
- Cliquez sur l'**étoile** pour mettre une map en favori. L'onglet **Favorites** ne montre que celles-ci
  (enregistrées dans `data\DLeveryMaps\favorites.txt`).
- Clic pour sélectionner, Ctrl+clic pour en ajouter une, Maj+clic pour une plage. **Add to favorites** marche aussi sur la sélection.
- Clic droit : **Play in freeplay** (jouer), **Add to favorites** (favori), **Share: copy the map's link** (partager),
  **Copy the direct download link**, **Open on modifyapp.com**, **Open its folder**, **Delete & blacklist**
  (supprimer et liste noire), **Delete...**, **Blacklist**.

Quand une map plante ou ne vous plaît pas : clic droit > **Delete & blacklist**. Elle est supprimée tout de suite et plus jamais téléchargée.

### La liste des maps n'est pas en direct

DLeveryMaps lit sa propre copie des maps de modifyapp.com, que nous mettons à jour de temps en temps. Les nouvelles maps, les nouvelles versions,
les notes et les nombres de téléchargements peuvent mettre un moment à apparaître. **Refresh list** récupère notre dernière copie ; survolez **Info** pour voir sa date.
Pour les toutes dernières maps, regardez sur [modifyapp.com](https://modifyapp.com/rocket-league/maps).

### Maps à télécharger

**Get new maps** liste toutes les maps que vous pouvez télécharger, les 50 prochaines étant cochées, dans l'ordre choisi avec **Sort by**.
Décochez celles que vous ne voulez pas, cochez-en d'autres, puis cliquez sur **Download next 50 maps**. **Refresh list** ouvre cette liste.
Le nom du `.upk` s'affiche une fois la map téléchargée.

### Toutes les maps du site

Toutes les maps du site sont listées avec leur image d'aperçu (décochez **Pictures** pour une liste compacte).
Survolez une image pour l'agrandir. **Search** cherche par nom ou par auteur, et **Show** filtre la liste :
toutes, installées, non installées, sur liste noire, ou à problème (échec, pas de téléchargement, doublons).
Après le premier scan, la liste est enregistrée et s'affiche tout de suite la fois suivante ; elle est mise à jour au chargement du plugin, ou avec **Refresh list**.
Chaque map affiche sa note, son nombre de téléchargements et sa version. **Sort by** trie la liste
par téléchargements, note, date, nom, taille ou créateur ; recliquez sur le même bouton pour inverser l'ordre. **Download next 50 maps** suit
aussi cet ordre. **Double-cliquez sur une map pour la télécharger**, ou sélectionnez des maps et cliquez sur **Download selected**.

### Supprimer et liste noire

Cliquez sur des maps pour les sélectionner (Maj+clic pour une plage, **Select shown** sélectionne tout ce que le filtre affiche), puis :

- **Delete selected...** supprime leurs dossiers du dossier mods. Avec **Blacklist them** coché (par défaut),
  **Download next 50 maps** ne les télécharge plus jamais.
- **Blacklist selected** garde les fichiers mais arrête les téléchargements et les mises à jour de ces maps.
- **Remove from blacklist** permet au prochain téléchargement de les remettre.

Clic droit sur une map pour les mêmes actions, sa page sur modifyapp.com ou son dossier. Une map sur laquelle vous
jouez ne peut pas être supprimée avant de la quitter. La liste noire est dans
`%APPDATA%\bakkesmod\bakkesmod\data\DLeveryMaps\blacklist.txt` (une ligne `id<TAB>titre` par map).

### Maps en double

Rocket League indexe tous les packages sous `CookedPCConsole`. Deux fichiers portant le même nom font apparaître
le message « Ambiguous package name » au démarrage, et plusieurs maps du site sont des copies du même fichier.
DLeveryMaps n'installe jamais une map dont le nom de package est déjà utilisé, par une autre map ou par le jeu
lui-même ; il l'affiche comme « Duplicate (skipped) ». Au chargement, après chaque téléchargement, ou quand vous
appuyez sur **Fix duplicates**, il déplace les copies en trop dans `<rocketleague>\DLeveryMaps_duplicates`.
Il garde d'abord les dossiers que vous avez ajoutés vous-même, puis la mise en ligne la plus ancienne.
**Delete duplicates...** (ou `dlm_delete_duplicates`) les supprime pour de bon.

### Bon à savoir

- La collection complète prend environ 45 Go d’espace disque une fois installée (décembre 2026).
- Certaines maps du site n'ont pas de fichier à télécharger, et quelques liens sont morts (HTTP 404). Le plugin liste les deux.
- Les maps installées sont notées dans `<mods>\.dleverymaps.tsv`.
- Réglages : `%APPDATA%\bakkesmod\bakkesmod\data\DLeveryMaps\settings.txt`. Le même dossier contient `blacklist.txt`,
  la liste des maps enregistrée (`maps.tsv`) et les images d'aperçu (`pictures\`, quelques Ko chacune).

## Compiler

Il faut les outils de compilation C++ de Visual Studio 2022, CMake et le SDK BakkesMod. L'installation de BakkesMod
place le SDK dans `%APPDATA%\bakkesmod\bakkesmod\bakkesmodsdk` ; vous pouvez aussi utiliser un clone de
[BakkesModSDK](https://github.com/bakkesmodorg/BakkesModSDK). Lancez ces commandes dans une
**x64 Native Tools Command Prompt for VS 2022** :

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=cl
    cmake --build build

Pour un autre dossier de SDK, ajoutez `-DBAKKESMOD_SDK=<chemin>`. Le résultat est `build\DLeveryMaps.dll`.
`external/imgui` est le `imgui_bm.zip` du SDK BakkesMod.

## Désinstaller

- Depuis modifyapp.com : appuyez sur **F2**, allez dans **Plugins > Plugin Manager** et désinstallez DLeveryMaps. Vos maps restent dans le dossier mods.
- Installé avec le setup facultatif : **Paramètres > Applications > Applications installées > DLeveryMaps > Désinstaller**, ou lancez `DLeveryMaps_Setup.exe`
  et cliquez sur **Uninstall...** (ou `DLeveryMaps_Setup.exe /uninstall`). Il retire le plugin, sa ligne dans
  `plugins.cfg` et ses réglages, et peut aussi supprimer les maps qu'il a téléchargées.
- À la main : fermez Rocket League, supprimez `plugins\DLeveryMaps.dll`, retirez `plugin load dleverymaps` de
  `cfg\plugins.cfg`, et supprimez `data\DLeveryMaps`. Vos maps restent dans le dossier mods.

## Organisation du dépôt

| Dossier | Contenu |
|---|---|
| `src/`, `CMakeLists.txt`, `external/imgui/` | Le plugin |
| `exe/` | `DLeveryMaps_Setup.exe`, l'installateur Windows : sources et `build-downloads.bat`. Voir [exe/README.md](exe/README.md) |
| `Website/` | Le site [DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com). Voir [Website/README.txt](Website/README.txt) |

`exe\build-downloads.bat` compile le plugin, l'installateur et le zip dans `Website\downloads\`.
Ces fichiers ne sont pas dans git ; ils sont joints à chaque [version](../../releases).

## Licence

MIT. Voir [LICENSE](LICENSE). Dear ImGui (`external/imgui`) est sous licence MIT, par Omar Cornut.
Les maps sont créées par leurs auteurs et hébergées sur modifyapp.com. DLeveryMaps ne fait que les télécharger.
