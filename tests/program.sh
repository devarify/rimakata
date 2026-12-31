#!/bin/bash
# The released program, byte for byte as in dist/, on a pretend Disc: a private file system with its folders, a screen made of a
# file, and a finger made of a pipe. program.sh <folder of the tools> <folder for pictures> [program]
cd "$(dirname "$0")/.." || exit 2
if [ "$1" = --di-dalam ]; then # started by the last lines below, where the root is the pretend Disc
    python3 -I tests/make_music.py /tmp/sdcard/Music > /dev/null 2>&1; python3 -I tests/make_stock.py /usr/data/fiio/db /tmp/sdcard/Music LANGUAGE=2 WORK_MODE=0 > /dev/null 2>&1
    export PATH=$PWD/tests/alat:$PATH
    exec timeout 100 python3 -I tests/program.py "$OUT" "$VERSI" "$Q" -L "$ROOT" -E LD_PRELOAD=/tmp/pustaka/tiruan.so -E RIMAKATA_DECODER=/tmp/pustaka/libfake.so "$ROOT/lib/ld.so.1" --library-path "/tmp/pustaka:$ROOT/lib" "$PROGRAM"
fi
D=$1; OUT=$2; B=${3:-dist/apps/rimakata/rimakata}; SDK=$D/sdk; T=$SDK/third_party; W=$D/build/asli
[ -f "$B" ] && mkdir -p "$W" "$OUT" || exit 2
unshare -rm true 2> /dev/null || { echo "dilewati: sistem ini tidak mengizinkan sistem file buatan (unshare). 0 lulus, 0 gagal"; exit 0; }
F="-O1 -std=gnu11 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -w -shared -fPIC -pthread -Isrc -Itests -I$SDK/include -I$T/fiio_decoder/include -I$T/tinyalsa/include/tinyalsa"
CC=$SDK/toolchain/bin/mips-linux-gnu-gcc; L=$D/hostlibs/root/usr/lib/x86_64-linux-gnu
# shellcheck disable=SC2086
LD_LIBRARY_PATH=$L $CC $F tests/fake_decoder.c -o "$W/libfake.so" && LD_LIBRARY_PATH=$L $CC $F tests/program.c tests/fake_hw.c -o "$W/tiruan.so" -ldl || { echo "GAGAL: perangkat tiruannya tidak terbangun"; exit 1; }
# The Disc's loader wants the nan2008 mark on libraries, the emulator's refuses it.
python3 -I - "$(dirname "$B")/libdisc_hw.so.1" "$T/tinyalsa/lib/libtinyalsa.so.1.1.1" "$W" <<'PY' || exit 1
import sys
for f, name in zip(sys.argv[1:3], ("libdisc_hw.so.1", "libtinyalsa.so.1")):
    d = bytearray(open(f, "rb").read()); d[37] &= ~4; open(f"{sys.argv[3]}/{name}", "wb").write(d)
PY
export HERE=$PWD OUT B W ROOT=$SDK/toolchain/usr/mipsel-linux-gnu Q=$D/qemu/root/usr/bin/qemu-mipsel-static VERSI
VERSI=$(sed -n 's/^VERSION := //p' Makefile); R=$(mktemp -d /tmp/rimakata-asli-XXXXXX); export R
# Everything below happens in memory, in a file system that only these programs see and that is gone when they end.
# shellcheck disable=SC2016
unshare -rm bash -c '
mount -t tmpfs none "$R" || exit 1
for d in /usr/*; do mkdir -p "$R$d"; mount --rbind "$d" "$R$d" 2> /dev/null; done
for d in proc dev home mnt etc run; do mkdir -p "$R/$d"; mount --rbind "/$d" "$R/$d"; done
for l in bin sbin lib lib64 lib32 libx32; do if [ -L /$l ]; then ln -s "$(readlink /$l)" "$R/$l"; elif [ -d /$l ]; then mkdir -p "$R/$l"; mount --rbind /$l "$R/$l"; fi; done
A=/tmp/sdcard/apps/rimakata; mkdir -p "$R$A" "$R/tmp/pustaka" "$R/usr/data/rimakata" "$R/usr/data/fiio/db" "$R/usr/project/config/fonts"
cp dist/apps/rimakata/* "$R$A/"; cp "$B" "$R$A/rimakata"; chmod +x "$R$A/rimakata"; cp "$W"/tiruan.so "$W"/lib*.so* "$R/tmp/pustaka/"
export LAYAR=/tmp/layar JARI=/tmp/jari TOMBOL=/tmp/tombol KEADAAN=/tmp/keadaan PROGRAM=$A/rimakata
head -c 1036800 /dev/zero > "$R$LAYAR"; mkfifo "$R$JARI" "$R$TOMBOL"
exec chroot "$R" bash "$HERE/tests/program.sh" --di-dalam'; code=$?; rmdir "$R" 2> /dev/null; exit $code
