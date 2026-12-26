#!/bin/sh
# Compila el mod y ejecuta las pruebas / Builds the mod and runs the tests.
# Debian/Ubuntu: apt install gcc gcc-mingw-w64-x86-64
set -e
cd "$(dirname "$0")"
mkdir -p out
gcc -O1 -w -Itests/shim -o out/test_tiendas tests/test_tiendas.c
out/test_tiendas > out/test.log || { cat out/test.log; exit 1; }
tail -1 out/test.log
x86_64-w64-mingw32-gcc -O2 -std=gnu11 -shared -static -s -o out/TodasLasTiendas.dll src/qol.c
echo "OK: out/TodasLasTiendas.dll"
