# Cómo funciona el código

[English](HOW-IT-WORKS.md)

## La idea

El juego guarda la ropa de cada personaje en un árbol con unos 250 **tipos** (camisetas, gorras, etc.). Cada tipo ya contiene las prendas de todas las tiendas. Al abrir un perchero, el juego pide la lista de su tipo y pregunta, prenda por prenda, si esta tienda la vende. El mod cambia esas dos respuestas, solo en memoria.

## Paso a paso

1. **Carga** (`DllMain`, `init_thread`): busca el juego en memoria y comprueba que sea la versión 1.0.2.1. Si no lo es, no hace nada.
2. **Enganches** (`install`, `qol_hook.h`): intercepta cinco funciones, y antes comprueba sus primeros bytes. Si otro mod las cambió, no las toca.
3. **Qué se vende** (`qol_union.h`): reúne en una lista ordenada todos los pares prenda-perchero de todas las tiendas. Lo que ninguna tienda vende queda fuera.
4. **Categorías** (`qol_spread.h`): asigna cada tipo a la sección del clóset donde está la mayoría de sus prendas.
5. **Reparto** (`qol_spread_build`): cada tipo sin perchero propio recibe primero un lugar en un perchero de su categoría. Después cada perchero se completa con los tipos más cercanos, hasta `max_tiles`.
6. **Abrir un perchero** (`wardrobe`): entrega las prendas propias y luego las de la categoría.
7. **¿Se vende aquí?** (`d_f0`): responde "sí" solo para los percheros de esta tienda y las prendas entregadas al perchero abierto.

El menú, los precios, los bloqueos y la compra siguen siendo los del juego.

## Por qué hay límites

Al entrar a una tienda, el juego pregunta por todos los tipos, no solo por los que tiene la tienda. La primera versión respondía "sí" a todos y además creaba muchas pestañas, y el juego se cerraba. Por eso ahora solo se amplían los percheros de la tienda, las pestañas vienen apagadas y hay un máximo por perchero.

## Archivos

| Archivo | Contenido | Origen |
|---|---|---|
| `src/qol.c` | Carga, enganches, configuración y registro | AnyRack, modificado |
| `src/qol_union.h` | Prendas a la venta en cualquier tienda | Nuevo |
| `src/qol_spread.h` | Categorías y reparto entre percheros | Nuevo |
| `src/qol_tabs.h` | Pestañas (experimental) | AnyRack, modificado |
| `src/qol_catalog.h` | Lectura del catálogo del juego | AnyRack |
| `src/qol_hook.h` | Enganches | AnyRack |
| `src/qol_wardrobe.h` | Detección del perchero abierto | AnyRack |
| `tests/test_tiendas.c` | Prueba con un catálogo simulado | Nuevo |

## Compilar

En Debian o Ubuntu: `apt install gcc gcc-mingw-w64-x86-64` y luego `./build.sh`. Ejecuta las pruebas y deja la DLL en `out/`.
