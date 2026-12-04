#!/usr/bin/env bash
# Build functional-group DLLs (multiple real runtimes per DLL).
set -e
cd "$(dirname "$0")"
D=third_party
CC="x86_64-w64-mingw32-gcc -O2 -static -w"
CXX="x86_64-w64-mingw32-g++ -O1 -static -w"
mkdir -p bin obj obj/lox obj/pc
LUA_SRC=$(ls $D/lua-5.4.7/src/*.c | grep -vE 'lua\.c|luac\.c')
QJS="$D/quickjs-2024-01-13/quickjs.c $D/quickjs-2024-01-13/libregexp.c $D/quickjs-2024-01-13/libunicode.c $D/quickjs-2024-01-13/cutils.c $D/quickjs-2024-01-13/libbf.c"
WREN="$D/wren/src/vm/wren_compiler.c $D/wren/src/vm/wren_core.c $D/wren/src/vm/wren_debug.c $D/wren/src/vm/wren_primitive.c $D/wren/src/vm/wren_utils.c $D/wren/src/vm/wren_value.c $D/wren/src/vm/wren_vm.c $D/wren/src/optional/wren_opt_meta.c $D/wren/src/optional/wren_opt_random.c"
SQ="$D/squirrel/squirrel/sqapi.cpp $D/squirrel/squirrel/sqbaselib.cpp $D/squirrel/squirrel/sqclass.cpp $D/squirrel/squirrel/sqcompiler.cpp $D/squirrel/squirrel/sqdebug.cpp $D/squirrel/squirrel/sqfuncstate.cpp $D/squirrel/squirrel/sqlexer.cpp $D/squirrel/squirrel/sqmem.cpp $D/squirrel/squirrel/sqobject.cpp $D/squirrel/squirrel/sqstate.cpp $D/squirrel/squirrel/sqtable.cpp $D/squirrel/squirrel/sqvm.cpp $D/squirrel/sqstdlib/sqstdaux.cpp $D/squirrel/sqstdlib/sqstdmath.cpp $D/squirrel/sqstdlib/sqstdstring.cpp $D/squirrel/sqstdlib/sqstdrex.cpp"
# --- clox (real bytecode VM) : everything except its own main.c
LOX_SRC=$(ls $D/lox/c/*.c | grep -v 'main\.c')
# --- PicoC (real C interpreter) : main.c has main(), unistd.c needs chroot/fork
PC_SRC="$(ls $D/picoc/*.c | grep -v 'picoc\.c') $(ls $D/picoc/cstdlib/*.c | grep -v 'unistd\.c') $D/picoc/platform/platform_unix.c $D/picoc/platform/library_unix.c"

INC="-I$D/mruby/include -I$D/lua-5.4.7/src -I$D/quickjs-2024-01-13 -I$D/tinyscheme-1.41 -I$D/wren/src/include -I$D/wren/src/vm -I$D/wren/src/optional -I$D/squirrel/include -I$D/squirrel/squirrel -I$D/squirrel/sqstdlib -I$D/jimtcl -I$D/lox/c -I$D/picoc -I$D/janet/src/include -I$D/janet/src/conf -I$D/chaiscript/include"
DEFS="-DCONFIG_VERSION=\"2024-01-13\" -DSTANDALONE=0 -DUSE_INTERFACE=1 -DUSE_MATH=1 -DUSE_DL=0 -DUSE_ASCII_NAMES=0 -DUSE_STRLWR=0 -DUNIX_HOST"

# Fortran kernel (real gfortran)
x86_64-w64-mingw32-gfortran -O2 -c fortran/kern.f90 -o obj/kern.o 2>/dev/null || true

# C objects
for f in src/rt_lua.c src/rt_javascript.c src/rt_scheme.c src/rt_python.c src/rt_wren.c src/rt_tcl.c src/rt_ruby.c src/rt_forth.c src/rt_basic.c src/rt_fortran.c src/rt_whitespace.c src/rt_brainfuck.c src/rt_befunge.c src/rt_ook.c src/rt_lox.c src/rt_picoc.c src/rt_janet.c src/rt_prolog.c src/rt_logo.c src/rt_apl.c src/rt_smalltalk.c src/group_scripting.c src/group_classic.c src/group_esoteric.c $LUA_SRC $QJS $D/tinyscheme-1.41/scheme.c $WREN $D/janet/build/c/janet.c; do
  o=obj/$(basename "$f" .c).o
  $CC -c $INC $DEFS -o "$o" "$f" 2>/dev/null
done
# clox objects (own dir, avoid basename clashes with picoc table.c/value.c)
for f in $LOX_SRC; do
  $CC -c $INC $DEFS -Drules=clox_parse_rules -o obj/lox/$(basename "$f" .c).o "$f" 2>/dev/null
done
# PicoC objects
for f in $PC_SRC; do
  $CC -c $INC $DEFS -o obj/pc/$(basename "$f" .c).o "$f" 2>/dev/null
done
# C++ objects (squirrel + chaiscript)
for f in src/rt_squirrel.cpp $SQ; do
  o=obj/$(basename "$f" .cpp).o
  $CXX -c $INC -o "$o" "$f" 2>/dev/null
done
$CXX -c $INC -DCHAISCRIPT_NO_THREADS -DCHAISCRIPT_NO_THREADS_WARNING -o obj/rt_chaiscript.o src/rt_chaiscript.cpp

SCRIPT_OBJS="obj/group_scripting.o obj/rt_lua.o obj/rt_javascript.o obj/rt_scheme.o obj/rt_python.o obj/rt_wren.o obj/rt_tcl.o obj/rt_ruby.o obj/rt_squirrel.o obj/rt_lox.o obj/rt_picoc.o obj/rt_janet.o obj/rt_chaiscript.o obj/rt_smalltalk.o obj/janet.o"
for f in $LUA_SRC $QJS $D/tinyscheme-1.41/scheme.c $WREN $SQ; do b=$(basename "$f"); b=${b%.*}; SCRIPT_OBJS="$SCRIPT_OBJS obj/$b.o"; done
for f in $LOX_SRC; do SCRIPT_OBJS="$SCRIPT_OBJS obj/lox/$(basename "$f" .c).o"; done
for f in $PC_SRC; do SCRIPT_OBJS="$SCRIPT_OBJS obj/pc/$(basename "$f" .c).o"; done
$CXX -shared -o bin/alumine-scripting.dll $SCRIPT_OBJS $D/jimtcl/libjim.a $D/mruby/lib/libmruby.a -lws2_32 -lpsapi -lmswsock -lm -lpthread
$CC -shared -o bin/alumine-classic.dll obj/group_classic.o obj/rt_forth.o obj/rt_basic.o obj/rt_fortran.o obj/rt_prolog.o obj/rt_logo.o obj/rt_apl.o obj/kern.o -lgfortran -lquadmath -lm
$CC -shared -o bin/alumine-esoteric.dll obj/group_esoteric.o obj/rt_whitespace.o obj/rt_brainfuck.o obj/rt_befunge.o obj/rt_ook.o
x86_64-w64-mingw32-gcc -O2 -static -w -o bin/test2.exe src/test2.c
x86_64-w64-mingw32-gcc -O2 -static -w -o bin/test3.exe src/test3.c
echo "group build ok"
