# Todas las Tiendas · Every Store

**[Español](#español) · [English](#english)** — [Descargar / Download 3.0.0](https://github.com/matiasdelbulla/TodasLasTiendas/raw/main/download/TodasLasTiendas-3.0.0.zip)

Mod para el modo historia de **GTA VI 1.0.2.1 en PC**. / Story mode mod for **GTA VI 1.0.2.1 on PC**.

---

## Español

En cualquier tienda de ropa, cada perchero muestra las prendas que se venden en **todas** las tiendas del juego, por categoría. Funciona con Jason y Lucia.

- **Primero el tipo del perchero:** en camisetas salen todas las camisetas que se venden en el juego.
- **Después, el resto de su categoría**, según las secciones del clóset del propio juego.
- **Compra normal:** usa el menú y los precios del juego. Lo comprado queda en el clóset.
- **Lo bloqueado sigue bloqueado**, y no aparece lo que ninguna tienda vende.
- **No modifica archivos del juego:** es una DLL y su configuración.

### Instalación

1. Respalda tus partidas guardadas y cierra el juego.
2. Descarga [TodasLasTiendas-3.0.0.zip](https://github.com/matiasdelbulla/TodasLasTiendas/raw/main/download/TodasLasTiendas-3.0.0.zip).
3. De su carpeta `mods`, copia `TodasLasTiendas.dll` y `TodasLasTiendas.ini` a la carpeta `mods`, junto a `vodka.exe` o `larp.exe`.
4. Si tienes AnyRack, deshabilítalo: este mod lo reemplaza y los dos chocan.
5. Entra a una tienda de ropa y abre un perchero.

**Desinstalar:** borra esos dos archivos. La ropa comprada es la normal del juego.

### Compatibilidad

| | |
|---|---|
| VODKA, juego 1.0.2.1 | Probado |
| LarpCity, Larp y variantes | Debería funcionar, sin probar |
| Otra versión del juego | El mod no hace nada |
| PS5, Xbox, GTA V, FiveM, online | No compatible |
| Junto a VISE, Menyoo y Homestead | Probado |
| Junto a AnyRack | No, chocan |
| Junto a ExtendedShops | Sin probar; usa las mismas funciones de tienda |

### Configuración (`TodasLasTiendas.ini`)

| Opción | Valor | Qué hace |
|---|---|---|
| `all_racks` | `1` | `0` apaga el mod |
| `all_stores` | `1` | `0` muestra solo la ropa de esa tienda |
| `everything` | `1` | `0` muestra solo el tipo exacto del perchero |
| `max_tiles` | `500` | Máximo de prendas por perchero |
| `tabs`, `extra_tabs` | `0` | Pestañas. Experimental: puede cerrar el juego |
| `other_shops` | `0` | Otras tiendas. Experimental y sin probar |
| `debug` | `0` | `1` escribe un registro largo |

### Límites conocidos

- Si la tienda no tiene ningún perchero de una categoría, esa categoría no aparece.
- Si una categoría supera `max_tiles`, se reparte entre los percheros de esa categoría. En tiendas con pocos percheros puede quedar ropa fuera.
- Si el juego se cierra al abrir un perchero, baja `max_tiles` a `250`.

En la prueba, una tienda dejó disponibles 2.089 de 2.094 prendas con Jason, y otra 2.245 de 2.250 con Lucia.

### ¿Un problema?

Abre un [issue](../../issues) con tu programa y versión, la tienda, el personaje y el archivo `mods/TodasLasTiendas.log`.

### Código fuente

[Cómo funciona el código](docs/COMO-FUNCIONA.md). Para compilar y probar en Linux: `./build.sh`.

### Créditos y licencia

Es una versión modificada de **[AnyRack 1.0.0](https://github.com/TripsHD/AnyRack), de TripsHD**. Los nombres y direcciones de funciones vienen de [VISE](https://github.com/letilav0/VISE) y de las notas de [ExtendedShops](https://github.com/iMex6K/ExtendedShops) (iMex6K), según los créditos de AnyRack. Hecho con ayuda de Claude.

Licencia [GPL-3.0](LICENSE). No incluye archivos del juego. No está afiliado a Rockstar Games ni a Take-Two Interactive.

---

## English

In any clothing store, each rack shows the pieces sold in **every** store of the game, by category. Works for Jason and Lucia.

- **The rack's own kind first:** the T-shirt rack holds every T-shirt sold in the game.
- **Then the rest of its category**, following the sections of the game's own wardrobe.
- **Normal purchases:** the game's own menu and prices. What you buy stays in your wardrobe.
- **Locked pieces stay locked**, and pieces no store sells are not shown.
- **No game files changed:** one DLL and its settings.

### Install

1. Back up your saves and close the game.
2. Download [TodasLasTiendas-3.0.0.zip](https://github.com/matiasdelbulla/TodasLasTiendas/raw/main/download/TodasLasTiendas-3.0.0.zip).
3. From its `mods` folder, copy `TodasLasTiendas.dll` and `TodasLasTiendas.ini` into the `mods` folder beside `vodka.exe` or `larp.exe`.
4. If you have AnyRack, disable it: this mod replaces it and the two conflict.
5. Walk into a clothing store and open a rack.

**Uninstall:** delete those two files. Clothes you bought are the game's ordinary items.

### Compatibility

| | |
|---|---|
| VODKA, game 1.0.2.1 | Tested |
| LarpCity, Larp and forks | Should work, untested |
| Any other game build | The mod does nothing |
| PS5, Xbox, GTA V, FiveM, online | Not supported |
| With VISE, Menyoo and Homestead | Tested |
| With AnyRack | No, they conflict |
| With ExtendedShops | Untested; it uses the same shop functions |

### Settings (`TodasLasTiendas.ini`)

| Setting | Value | What it does |
|---|---|---|
| `all_racks` | `1` | `0` turns the mod off |
| `all_stores` | `1` | `0` shows only this store's clothes |
| `everything` | `1` | `0` shows only the rack's exact kind |
| `max_tiles` | `500` | Most pieces per rack |
| `tabs`, `extra_tabs` | `0` | Tabs. Experimental: can crash the game |
| `other_shops` | `0` | Other shops. Experimental and untested |
| `debug` | `0` | `1` writes a long log |

### Known limits

- A category does not appear if the store has no rack for it.
- A category longer than `max_tiles` is shared among that category's racks. Stores with few racks may leave some pieces out.
- If the game closes when you open a rack, lower `max_tiles` to `250`.

In testing, one store offered 2,089 of 2,094 pieces as Jason, and another 2,245 of 2,250 as Lucia.

### Problems?

Open an [issue](../../issues) with your runner and version, the store, the character and `mods/TodasLasTiendas.log`.

### Source code

[How the code works](docs/HOW-IT-WORKS.md). To build and test on Linux: `./build.sh`.

### Credits and license

This is a modified version of **[AnyRack 1.0.0](https://github.com/TripsHD/AnyRack) by TripsHD**. Function names and addresses come from [VISE](https://github.com/letilav0/VISE) and the notes of [ExtendedShops](https://github.com/iMex6K/ExtendedShops) (iMex6K), as credited by AnyRack. Built with the help of Claude.

[GPL-3.0](LICENSE) license. No game files included. Not affiliated with Rockstar Games or Take-Two Interactive.
