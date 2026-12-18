# DLeveryMaps

[English](README.md) · [Français](README.fr.md) · **Español**

Un plugin de BakkesMod para Rocket League que descarga los mapas de
[modifyapp.com](https://modifyapp.com/rocket-league/maps) e instala cada uno en su propia
carpeta dentro de la carpeta `mods` del juego, donde el Workshop Map Loader los encuentra.

**Instálalo desde modifyapp.com: [modifyapp.com/rocket-league/plugins/933](https://modifyapp.com/rocket-league/plugins/933)** (ID del plugin `933`)

Sitio web: **[DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com)**

Por **WeConnected** · [www.aidellm.com](https://www.aidellm.com)

[![DLeveryMaps en Rocket League](Website/assets/plugin1.jpg)](https://dleverymaps.aidellm.com)

*DLeveryMaps en el juego: pulsa **F4**, haz clic en **Download next 50 maps** y luego haz clic en **Play** junto a un mapa en **My maps**.*

[![DLeveryMaps en Rocket League: ajustes y todos los mapas del sitio](Website/assets/plugin2.jpg)](https://dleverymaps.aidellm.com)

*La pestaña Settings y **All maps on the site** con el menú del clic derecho.*

> El plugin está en inglés, así que los nombres de los botones se dejan en inglés más abajo.

## Funciones

- Un solo botón, **Download next 50 maps**: descarga los siguientes mapas en el orden que elijas (más descargados, mejor valorados, más nuevos, nombre, tamaño o creador), hasta 50 al día. Los mapas con una actualización van primero.
- **Míralos antes** en **Get new maps**: los 50 siguientes están marcados. Desmarca los que no quieras y marca los que quieras.
- **¿Solo un mapa?** Haz clic en **Download** junto a él, o pega su enlace de modifyapp.com en **Download one map** (consola: `dlm_download <enlace>`).
- Vuelve a usarlo más tarde: los mapas que ya tienes se omiten y los que cambiaron en el sitio se actualizan.
- Encuentra la carpeta `mods` por sí solo (ajuste del Workshop Map Loader, instalación de Steam o Epic), o la eliges con **Browse...**.
- Evita el aviso «Ambiguous package name»: un mapa cuyo nombre de paquete ya está en uso no se instala, y las copias sobrantes se sacan del juego.
- **My maps**: todos los mapas de tu carpeta mods con su imagen de vista previa. **Haz clic en Play (o doble clic en un mapa) para jugarlo en juego libre (freeplay).** Ordénalos por valoración, descargas, más jugados, favoritos, creador, fecha, tamaño o nombre.
- **Cards o List**: ve tus mapas como tarjetas grandes con imagen o como una lista compacta (botón arriba a la derecha de la lista).
- **F4 abre DLeveryMaps** en cualquier momento del juego. Cambia la tecla (o desactívala) en la sección **Bind**.
- Haz clic en el enlace de un mapa para copiarlo y enviarlo a un amigo (una burbuja lo confirma). Una columna **Creator** muestra quién hizo cada mapa.
- **Favoritos**: haz clic en la estrella junto a un mapa (o clic derecho) y encuéntralo en la pestaña **Favorites**.
- Clic derecho en un mapa para compartirlo, o **Delete & blacklist** para borrarlo y ponerlo en la lista negra con un clic.
- **Show all maps on the site**: todos los mapas de modifyapp.com con su imagen, autor, valoración, descargas, versión, tamaño y estado.
- **Delete selected** borra los mapas que no quieres y los pone en la lista negra, para que nunca se vuelvan a descargar.
- Puedes seguir jugando mientras descarga. **Stop** cancela limpiamente.

## Instalación

### Recomendado: desde modifyapp.com

1. Abre **BakkesMod** (y Rocket League, si quieres).
2. Abre la [página de DLeveryMaps en modifyapp.com](https://modifyapp.com/rocket-league/plugins/933) y haz clic en **Install**. Si el navegador pide abrir BakkesMod, acéptalo.
3. O, en el juego: pulsa **F2**, ve a **Plugins > Plugin Manager**, escribe el ID del plugin `933` y haz clic en **Install**.
4. Pulsa **F4** (o **F2** > **Plugins > DLeveryMaps**) y haz clic en **Download next 50 maps**.

BakkesMod mantiene el plugin actualizado por ti.

### Otras formas

A mano:

1. Cierra Rocket League.
2. Copia `DLeveryMaps.dll` en `%APPDATA%\bakkesmod\bakkesmod\plugins`.
3. Añade esta línea a `%APPDATA%\bakkesmod\bakkesmod\cfg\plugins.cfg`:

       plugin load dleverymaps

4. Abre Rocket League con BakkesMod, pulsa **F2** y abre **Plugins > DLeveryMaps**.

`DLeveryMaps.dll` va adjunto en cada [versión](../../releases).

Opcional: si no puedes usar modifyapp.com, `DLeveryMaps_Setup.exe` (en la página de [versiones](../../releases))
copia el plugin en BakkesMod y lo activa por ti.

## Uso

1. Comprueba la carpeta de instalación, **Install folder** (`...\rocketleague\TAGame\CookedPCConsole\mods`).
2. Pulsa **Download next 50 maps**.

Comandos de consola: `dlm_scan`, `dlm_download_all`, `dlm_fix_duplicates`, `dlm_delete_duplicates`, `dlm_stop`,
`dlm_delete <id> ...` (borrar y poner en la lista negra), `dlm_blacklist <id> ...`, `dlm_unblacklist <id> ...`.
El id es el número del enlace que se copia con clic derecho en el mapa (**Share: copy the map's link**):
`modifyapp.com/rocket-league/maps/<id>`. Los números antiguos de bakkesplugins.com también funcionan.

### Tus mapas

**My maps** muestra todos los mapas de tu carpeta mods, incluso los que añadiste tú, con su imagen de vista
previa (la de modifyapp.com, o una imagen dentro de la carpeta del mapa). Los títulos y los creadores vienen de la lista de mapas.

- Haz clic en **Play**, o **doble clic** en un mapa, para jugarlo en juego libre (comando `load_workshop` de BakkesMod). Sal antes de las partidas en línea.
- **Sort by** los ordena por nombre, valoración, descargas, más jugados, favoritos, creador, fecha o tamaño; vuelve a hacer clic en el mismo botón para invertir el orden.
  **Most played** cuenta las veces que iniciaste un mapa desde DLeveryMaps.
- Columnas: imagen, **Play**, **Map**, **Rating** (valoración), **Downloads** (descargas), **Played** (veces jugado), **Map file** (el nombre real del archivo `.upk`/`.udk`, p. ej. `LethMinigolf3Final.upk`),
  **Creator** (creador), **Date** (fecha), **Size** (tamaño) y **Link** (enlace). El nombre del archivo suele ser más fácil de encontrar con **Search** que el título del sitio; haz clic para copiarlo. Haz clic en el enlace para copiarlo:
  una burbujita dice «Link copied!», listo para pegar a un amigo. Los creadores vienen de modifyapp.com.
- Haz clic en la **estrella** para añadir un mapa a favoritos. La pestaña **Favorites** muestra solo esos mapas
  (guardados en `data\DLeveryMaps\favorites.txt`).
- Clic para seleccionar, Ctrl+clic para añadir uno, Mayús+clic para un rango. **Add to favorites** también sirve para la selección.
- Clic derecho: **Play in freeplay** (jugar), **Add to favorites** (favorito), **Share: copy the map's link** (compartir),
  **Copy the direct download link**, **Open on modifyapp.com**, **Open its folder**, **Delete & blacklist**
  (borrar y lista negra), **Delete...**, **Blacklist**.

Cuando un mapa se cuelga o no te gusta: clic derecho > **Delete & blacklist**. Se borra al instante y nunca se vuelve a descargar.

### La lista de mapas no es en directo

DLeveryMaps lee su propia copia de los mapas de modifyapp.com, que actualizamos de vez en cuando. Los mapas nuevos, las versiones nuevas,
las valoraciones y los números de descargas pueden tardar un tiempo en aparecer. **Refresh list** obtiene nuestra última copia; pasa el ratón sobre **Info** para ver su fecha.
Para los mapas más recientes, mira en [modifyapp.com](https://modifyapp.com/rocket-league/maps).

### Mapas para descargar

**Get new maps** muestra todos los mapas que puedes descargar, con los 50 siguientes marcados, en el orden elegido con **Sort by**.
Desmarca los que no quieras, marca otros y haz clic en **Download next 50 maps**. **Refresh list** abre esta lista.
El nombre del `.upk` aparece cuando el mapa está descargado.

### Todos los mapas del sitio

Todos los mapas del sitio aparecen con su imagen de vista previa (desmarca **Pictures** para una lista compacta).
Pasa el ratón sobre una imagen para verla más grande. **Search** busca por nombre o autor, y **Show** filtra la lista:
todos, instalados, no instalados, en la lista negra, o con problemas (fallidos, sin descarga, duplicados).
Tras el primer escaneo la lista se guarda y aparece al instante la próxima vez; se actualiza al cargar el plugin, o con **Refresh list**.
Cada mapa muestra su valoración, su número de descargas y su versión. **Sort by** ordena la lista
por descargas, valoración, fecha, nombre, tamaño o creador; vuelve a hacer clic en el mismo botón para invertir el orden. **Download next 50 maps** también
sigue este orden. **Haz doble clic en un mapa para descargarlo**, o selecciona mapas y haz clic en **Download selected**.

### Borrar y lista negra

Haz clic en los mapas para seleccionarlos (Mayús+clic para un rango, **Select shown** selecciona todo lo que muestra el filtro), y luego:

- **Delete selected...** borra sus carpetas de la carpeta mods. Con **Blacklist them** marcado (por defecto),
  **Download next 50 maps** nunca los vuelve a descargar.
- **Blacklist selected** conserva los archivos pero detiene las descargas y actualizaciones de esos mapas.
- **Remove from blacklist** deja que la próxima descarga los vuelva a traer.

Clic derecho en un mapa para las mismas acciones, su página en modifyapp.com o su carpeta. Un mapa en el que estás
jugando no se puede borrar hasta que salgas de él. La lista negra está en
`%APPDATA%\bakkesmod\bakkesmod\data\DLeveryMaps\blacklist.txt` (una línea `id<TAB>título` por mapa).

### Mapas duplicados

Rocket League indexa todos los paquetes dentro de `CookedPCConsole`. Dos archivos con el mismo nombre provocan el aviso
«Ambiguous package name» al iniciar, y varios mapas del sitio son copias del mismo archivo. DLeveryMaps nunca instala
un mapa cuyo nombre de paquete ya usa otro mapa o el propio juego; lo muestra como «Duplicate (skipped)». Al cargar,
después de cada descarga, o al pulsar **Fix duplicates**, mueve las copias sobrantes a
`<rocketleague>\DLeveryMaps_duplicates`. Primero conserva las carpetas que añadiste tú, luego la subida más antigua.
**Delete duplicates...** (o `dlm_delete_duplicates`) las borra para siempre.

### Notas

- La colección completa ocupa unos 45 GB de espacio en disco una vez instalada (diciembre de 2026).
- Algunos mapas del sitio no tienen archivo de descarga, y algunos enlaces están rotos (HTTP 404). El plugin muestra ambos casos.
- Los mapas instalados se anotan en `<mods>\.dleverymaps.tsv`.
- Ajustes: `%APPDATA%\bakkesmod\bakkesmod\data\DLeveryMaps\settings.txt`. La misma carpeta contiene `blacklist.txt`,
  la lista de mapas guardada (`maps.tsv`) y las imágenes de vista previa (`pictures\`, unos pocos KB cada una).

## Compilar

Necesitas las herramientas de compilación de C++ de Visual Studio 2022, CMake y el SDK de BakkesMod. Al instalar
BakkesMod, el SDK queda en `%APPDATA%\bakkesmod\bakkesmod\bakkesmodsdk`; también puedes usar un clon de
[BakkesModSDK](https://github.com/bakkesmodorg/BakkesModSDK). Ejecuta estos comandos en un
**x64 Native Tools Command Prompt for VS 2022**:

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=cl
    cmake --build build

Para usar otra carpeta del SDK, añade `-DBAKKESMOD_SDK=<ruta>`. El resultado es `build\DLeveryMaps.dll`.
`external/imgui` es el `imgui_bm.zip` del SDK de BakkesMod.

## Desinstalar

- Desde modifyapp.com: pulsa **F2**, ve a **Plugins > Plugin Manager** y desinstala DLeveryMaps. Tus mapas se quedan en la carpeta mods.
- Instalado con el setup opcional: **Configuración > Aplicaciones > Aplicaciones instaladas > DLeveryMaps > Desinstalar**, o ejecuta `DLeveryMaps_Setup.exe`
  y haz clic en **Uninstall...** (o `DLeveryMaps_Setup.exe /uninstall`). Quita el plugin, su línea en `plugins.cfg`
  y sus ajustes, y también puede borrar los mapas que descargó.
- A mano: cierra Rocket League, borra `plugins\DLeveryMaps.dll`, quita `plugin load dleverymaps` de
  `cfg\plugins.cfg` y borra `data\DLeveryMaps`. Tus mapas se quedan en la carpeta mods.

## Estructura del repositorio

| Carpeta | Contenido |
|---|---|
| `src/`, `CMakeLists.txt`, `external/imgui/` | El plugin |
| `exe/` | `DLeveryMaps_Setup.exe`, el instalador de Windows: código fuente y `build-downloads.bat`. Ver [exe/README.md](exe/README.md) |
| `Website/` | El sitio [DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com). Ver [Website/README.txt](Website/README.txt) |

`exe\build-downloads.bat` compila el plugin, el instalador y el zip en `Website\downloads\`.
Esos archivos no están en git; van adjuntos en cada [versión](../../releases).

## Licencia

MIT. Ver [LICENSE](LICENSE). Dear ImGui (`external/imgui`) tiene licencia MIT, de Omar Cornut.
Los mapas son obra de sus autores y están alojados en modifyapp.com. DLeveryMaps solo los descarga.
