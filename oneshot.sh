#!/usr/bin/env bash
cd "$(dirname "$0")"
down=0
command -v x86_64-w64-mingw32-gcc >/dev/null || down=1
command -v x86_64-w64-mingw32-gfortran >/dev/null || down=1
test -x /usr/bin/wine64-stable || down=1
if [ "$down" = 1 ]; then
  echo "[setup] installing toolchain on $(hostname)"
  sudo apt-get update -qq
  sudo apt-get install -y --no-install-recommends gcc-mingw-w64-x86-64 g++-mingw-w64-x86-64 gfortran-mingw-w64-x86-64 wine64 >/dev/null
fi
command -v x86_64-w64-mingw32-gcc >/dev/null && echo "[setup] mingw ok"
test -x /usr/bin/wine64-stable && echo "[setup] wine ok"
bash relink.sh
export WINEDEBUG=-all WINEPREFIX=/home/user/.wine-alumine
run(){ timeout 1200 /usr/bin/wine64-stable "$@" 2>/dev/null; }
echo "=== TEST2 ==="; run bin/test2.exe . | tail -2
echo "=== TEST3 ==="; run bin/test3.exe . | tail -2
echo "=== TEST4 ==="; run bin/test4.exe . | tail -8
echo "=== BENCH ==="; run bin/bench.exe . | tail -70
echo "== done $(date) =="
