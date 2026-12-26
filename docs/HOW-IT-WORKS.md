# How the code works

[Español](COMO-FUNCIONA.md)

## The idea

The game keeps each character's clothing in a tree of about 250 **kinds** (T-shirts, caps and so on). Each kind already holds the pieces of every store. When a rack opens, the game asks for the list of its kind and then asks, piece by piece, whether this store sells it. The mod changes those two answers, in memory only.

## Step by step

1. **Loading** (`DllMain`, `init_thread`): finds the game in memory and checks that it is build 1.0.2.1. On any other build it does nothing.
2. **Hooks** (`install`, `qol_hook.h`): intercepts five functions after checking their first bytes. If another mod changed them, they are left alone.
3. **What is on sale** (`qol_union.h`): gathers the piece-rack pairs of every store into one sorted list. Pieces no store sells stay out.
4. **Categories** (`qol_spread.h`): assigns each kind to the wardrobe section that holds most of its pieces.
5. **Sharing out** (`qol_spread_build`): each kind without a rack of its own first gets a place at one rack of its category. Each rack is then filled with the nearest kinds, up to `max_tiles`.
6. **Opening a rack** (`wardrobe`): hands out the rack's own pieces, then those of the category.
7. **Is it sold here?** (`d_f0`): answers "yes" only for this store's racks and the pieces handed to the open rack.

The menu, prices, locks and purchase are still the game's own.

## Why there are limits

On entering a store, the game asks about every kind, not only those the store has. The first version said "yes" to all of them and also made many tabs, and the game crashed. So now only the store's own racks are extended, tabs are off by default and each rack has a maximum.

## Files

| File | Contents | Origin |
|---|---|---|
| `src/qol.c` | Loading, hooks, settings and log | AnyRack, modified |
| `src/qol_union.h` | Pieces on sale in any store | New |
| `src/qol_spread.h` | Categories and sharing among racks | New |
| `src/qol_tabs.h` | Tabs (experimental) | AnyRack, modified |
| `src/qol_catalog.h` | Reads the game's catalog | AnyRack |
| `src/qol_hook.h` | Hooks | AnyRack |
| `src/qol_wardrobe.h` | Detects the open rack | AnyRack |
| `tests/test_tiendas.c` | Test on a simulated catalog | New |

## Building

On Debian or Ubuntu: `apt install gcc gcc-mingw-w64-x86-64`, then `./build.sh`. It runs the tests and leaves the DLL in `out/`.
