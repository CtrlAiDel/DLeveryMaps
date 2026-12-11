# DLeveryMaps

[English](README.md) · [Français](README.fr.md) · **Español**

Un plugin de BakkesMod para Rocket League que descarga todos los mapas de
[bakkesplugins.com/maps](https://bakkesplugins.com/maps) e instala cada uno en su propia
carpeta dentro de la carpeta `mods` del juego, donde el Workshop Map Loader los encuentra.

**Instálalo desde bakkesplugins.com: [bakkesplugins.com/plugin/933](https://bakkesplugins.com/plugin/933)** (ID del plugin `933`)

Sitio web: **[DLeveryMaps.aidellm.com](https://dleverymaps.aidellm.com)**

Por **WeConnected** · [www.aidellm.com](https://www.aidellm.com)

[![DLeveryMaps en Rocket League](Website/assets/plugin.png)](https://dleverymaps.aidellm.com)

*DLeveryMaps en el juego: pulsa **F4**, haz clic en **Download all maps** y luego haz doble clic en un mapa en **Show your maps** para jugarlo.*

> El plugin está en inglés, así que los nombres de los botones se dejan en inglés más abajo.

## Funciones

- Un solo botón, **Download all maps**: lee toda la lista de mapas y luego descarga y extrae cada mapa, 3 a la vez por defecto (hasta 10).
- Vuelve a usarlo más tarde: los mapas que ya tienes se omiten y los que cambiaron en el sitio se actualizan.
- Encuentra la carpeta `mods` por sí solo (ajuste del Workshop Map Loader, instalación de Steam o Epic), o la eliges con **Browse...**.
- Evita el aviso «Ambiguous package name»: un mapa cuyo nombre de paquete ya está en uso no se instala, y las copias sobrantes se sacan del juego.
- **Show your maps**: todos los mapas de tu carpeta mods con su imagen de vista previa. **Haz doble clic en un mapa para jugarlo en juego libre (freeplay).**
- **F4 abre DLeveryMaps** en cualquier momento del juego. Cambia la tecla (o desactívala) en la sección **Bind**.
- Haz clic en el enlace de un mapa para copiarlo y enviarlo a un amigo (una burbuja lo confirma). Una columna **Creator** muestra quién hizo cada mapa.
- **Favoritos**: haz clic en la estrella junto a un mapa (o clic derecho) y encuéntralo en la pestaña **Favorites**.
- Clic derecho en un mapa para compartirlo, o **Delete & blacklist** para borrarlo y ponerlo en la lista negra con un clic.
- **Show all maps on the site**: todos los mapas de bakkesplugins.com con su imagen, autor, tamaño en disco y estado.
- **Delete selected** borra los mapas que no quieres y los pone en la lista negra, para que nunca se vuelvan a descargar.
- Puedes seguir jugando mientras descarga. **Stop** cancela limpiamente.

## Instalación

### Recomendado: desde bakkesplugins.com

1. Abre **BakkesMod** (y Rocket League, si quieres).
2. Abre la [página de DLeveryMaps en bakkesplugins.com](https://bakkesplugins.com/plugin/933) y haz clic en **Install**. Si el navegador pide abrir BakkesMod, acéptalo.
3. O, en el juego: pulsa **F2**, ve a **Plugins > Plugin Manager**, escribe el ID del plugin `933` y haz clic en **Install**.
4. Pulsa **F4** (o **F2** > **Plugins > DLeveryMaps**) y haz clic en **Download all maps**.

BakkesMod mantiene el plugin actualizado por ti.

### Otras formas

A mano:

1. Cierra Rocket League.
2. Copia `DLeveryMaps.dll` en `%APPDATA%\bakkesmod\bakkesmod\plugins`.
3. Añade esta línea a `%APPDATA%\bakkesmod\bakkesmod\cfg\plugins.cfg`:

       plugin load dleverymaps

4. Abre Rocket League con BakkesMod, pulsa **F2** y abre **Plugins > DLeveryMaps**.

`DLeveryMaps.dll` va adjunto en cada [versión](../../releases).

Opcional: si no puedes usar bakkesplugins.com, `DLeveryMaps_Setup.exe` (en la página de [versiones](../../releases))
copia el plugin en BakkesMod y lo activa por ti.

## Uso

1. Comprueba la carpeta de instalación, **Install folder** (`...\rocketleague\TAGame\CookedPCConsole\mods`).
2. Pulsa **Download all maps**.

Comandos de consola: `dlm_scan`, `dlm_download_all`, `dlm_fix_duplicates`, `dlm_delete_duplicates`, `dlm_stop`,
`dlm_delete <id> ...` (borrar y poner en la lista negra), `dlm_blacklist <id> ...`, `dlm_unblacklist <id> ...`.
El id es el número en la dirección del mapa, `bakkesplugins.com/maps/<id>`.

### Tus mapas

**Show your maps** muestra todos los mapas de tu carpeta mods, incluso los que añadiste tú, con su imagen de vista
previa (la de bakkesplugins.com, o una imagen dentro de la carpeta del mapa). No hace falta escanear el sitio.

- **Doble clic** en un mapa para jugarlo en juego libre (comando `load_workshop` de BakkesMod). Sal antes de las partidas en línea.
- Columnas: imagen, **Map** (con su tamaño), **Map file** (el nombre real del archivo `.upk`/`.udk`, p. ej. `LethMinigolf3Final.upk`),
  **Creator** (creador) y **Link** (enlace). El nombre del archivo suele ser más fácil de encontrar con **Search** que el título del sitio; haz clic para copiarlo. Haz clic en el enlace para copiarlo:
  una burbujita dice «Link copied!», listo para pegar a un amigo. Los creadores vienen de bakkesplugins.com.
- Haz clic en la **estrella** para añadir un mapa a favoritos. La pestaña **Favorites** muestra solo esos mapas
  (guardados en `data\DLeveryMaps\favorites.txt`).
- Clic para seleccionar, Ctrl+clic para añadir uno, Mayús+clic para un rango. **Add to favorites** también sirve para la selección.
- Clic derecho: **Play in freeplay** (jugar), **Add to favorites** (favorito), **Share: copy the map's link** (compartir),
  **Copy the direct download link**, **Open on bakkesplugins.com**, **Open its folder**, **Delete & blacklist**
  (borrar y lista negra), **Delete...**, **Blacklist**.

Cuando un mapa se cuelga o no te gusta: clic derecho > **Delete & blacklist**. Se borra al instante y nunca se vuelve a descargar.

### Todos los mapas del sitio

Todos los mapas del sitio aparecen con su imagen de vista previa (desmarca **Pictures** para una lista compacta).
Pasa el ratón sobre una imagen para verla más grande. **Search** busca por nombre o autor, y **Show** filtra la lista:
todos, instalados, no instalados, en la lista negra, o con problemas (fallidos, sin descarga, duplicados).
Tras el primer escaneo la lista se guarda y aparece al instante la próxima vez; **Scan site** la actualiza.

### Borrar y lista negra

Haz clic en los mapas para seleccionarlos (Mayús+clic para un rango, **Select shown** selecciona todo lo que muestra el filtro), y luego:

- **Delete selected...** borra sus carpetas de la carpeta mods. Con **Blacklist them** marcado (por defecto),
  **Download all maps** nunca los vuelve a descargar.
- **Blacklist selected** conserva los archivos pero detiene las descargas y actualizaciones de esos mapas.
- **Remove from blacklist** deja que la próxima descarga los vuelva a traer.

Clic derecho en un mapa para las mismas acciones, su página en bakkesplugins.com o su carpeta. Un mapa en el que estás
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

- La colección completa ocupa unos 18,6 GB en zips (diciembre de 2026), más una vez extraída.
- Algunos mapas del sitio no tienen archivo de descarga, y algunos enlaces están rotos (HTTP 404). El plugin muestra ambos casos.
- Los mapas instalados se anotan en `<mods>\.dleverymaps.tsv`. Si falta ese archivo, DLeveryMaps lee `.bakkesallmaps.tsv` del antiguo plugin BakkesAllMaps, así que esos mapas no se vuelven a descargar.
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

- Desde bakkesplugins.com: pulsa **F2**, ve a **Plugins > Plugin Manager** y desinstala DLeveryMaps. Tus mapas se quedan en la carpeta mods.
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
Los mapas son obra de sus autores y están alojados en bakkesplugins.com. DLeveryMaps solo los descarga.
