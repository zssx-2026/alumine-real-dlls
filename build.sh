#!/usr/bin/env bash
# 一键交叉编译全部真实语言 DLL (需要 x86_64-w64-mingw32-gcc)
set -e
cd "$(dirname "$0")"
D=third_party
CC="x86_64-w64-mingw32-gcc -O2 -static"
mkdir -p bin
$CC -shared -I$D/lua-5.4.7/src -o bin/alumine-lua.dll src/lua_dll.c $(ls $D/lua-5.4.7/src/*.c | grep -vE 'lua\.c|luac\.c') -lm
$CC -shared -I$D/quickjs-2024-01-13 -DCONFIG_VERSION='"2024-01-13"' -o bin/alumine-javascript.dll src/js_dll.c $D/quickjs-2024-01-13/quickjs.c $D/quickjs-2024-01-13/libregexp.c $D/quickjs-2024-01-13/libunicode.c $D/quickjs-2024-01-13/cutils.c $D/quickjs-2024-01-13/libbf.c -lm -lpthread
$CC -shared -I$D/tinyscheme-1.41 -DSTANDALONE=0 -DUSE_INTERFACE=1 -DUSE_MATH=1 -DUSE_DL=0 -DUSE_ASCII_NAMES=0 -DUSE_STRLWR=0 -o bin/alumine-scheme.dll src/scheme_dll.c $D/tinyscheme-1.41/scheme.c -lm
$CC -shared -o bin/alumine-python.dll src/py_dll.c
$CC -shared -o bin/alumine-forth.dll src/forth.c
$CC -shared -o bin/alumine-basic.dll src/basic.c
$CC -shared -o bin/alumine-whitespace.dll src/whitespace.c
x86_64-w64-mingw32-gcc -O2 -static -o bin/test.exe src/test.c
echo "build ok"
