#!/bin/bash
# The screens as MIPS code: what is linked is what the Disc gets, only main, the screen driver and the pretend device differ.
# mips-layar.sh <folder of the tools> [parts without "layar-"...]; started by tools/periksa.sh mips-layar, which builds the Disc's objects first
cd "$(dirname "$0")/.."; D=$1; shift; SDK=$D/sdk; T=$SDK/third_party; O=$D/build/make/disc; M=$D/build/mips-ui; mkdir -p "$M/log"; rm -f "$M/sim" "$M"/log/*
# The slow ones and those that measure time don't fit into an emulator.
[ $# -gt 0 ] || set -- shots play resume browse lyrics net disc tidur mati nirkabel volume eq dsd folder panjang jam2 simpan urut urut4 unduh redup besar1 besar8 dobel dobel2 ketik2 ketik3 ketik4
CC=$SDK/toolchain/bin/mips-linux-gnu-gcc; ROOT=$SDK/toolchain/usr/mipsel-linux-gnu; Q=$D/qemu/root/usr/bin/qemu-mipsel-static
(
    export LD_LIBRARY_PATH=$D/hostlibs/root/usr/lib/x86_64-linux-gnu
    I="-Isrc -Itests -Ithird_party -I$D/mbedtls/include -I$SDK/include -I$T/fiio_decoder/include -I$T/tinyalsa/include/tinyalsa -I$T/lvgl/include -I$T/lvgl/include/lvgl/src -I$T/freetype/include/freetype2"
    F="-O2 -g1 -std=gnu11 -w -pthread -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE -DRK_TEST -DRK_VERSION=\"$(sed -n 's/^VERSION := //p' Makefile)\" -DRK_BUILD_TIME=$(sed -n 's/^BUILD_TIME := //p' Makefile) -DMBEDTLS_CONFIG_FILE=<mbedtls_config.h>"
    rm -f "$M"/*.o "$M"/*.so
    for f in tests/sim tests/fake_hw src/util src/update src/clock; do $CC $F $I -c $f.c -o "$M/$(basename $f).o" & done # these three know they are tested
    $CC $F $I -shared -fPIC tests/fake_decoder.c -o "$M/libfake.so" & $CC -O2 -D_GNU_SOURCE -shared -fPIC tests/fake_alsa.c -o "$M/libfakealsa.so" & wait
    $CC -no-pie $(ls "$O"/*.o | grep -v '/main.o\|/fbdev.o\|/util.o\|/update.o\|/clock.o') "$M"/{sim,fake_hw,util,update,clock}.o "$O/libmbed.a" "$T/lvgl/lib/liblvgl.a" "$T/freetype/lib/libfreetype.a" -pthread -lm -ldl -latomic -o "$M/sim"
) 2>&1 | tail -20
[ -f "$M/sim" ] || { echo "GAGAL: layarnya tidak terbangun sebagai MIPS"; exit 1; }
# Of the emulated CPUs P5600 has the 64-bit FPU mode the Disc has, and it wants the nan2008 mark.
python3 -I - "$M/sim" <<'PY'
import sys
d = bytearray(open(sys.argv[1], "rb").read()); d[37] |= 4; open(sys.argv[1], "r+b").write(d)
PY
printf '#!/bin/sh\nexec %s -cpu P5600 -L %s %s "$@"\n' "$Q" "$ROOT" "$M/sim" > "$M/run"; chmod +x "$M/run"
export RIMAKATA_ALSA=$M/libfakealsa.so RIMAKATA_DECODER=$M/libfake.so QEMU_LD_PREFIX= PATH="$PWD/tests/alat:$PATH"
for p; do p=${p#layar-}; while [ "$(jobs -rp | wc -l)" -ge "${MOST:-6}" ]; do sleep 0.2; done; ( bash tests/ui.sh "$M/run" "$p" > "$M/log/$p" 2>&1; echo "keluar $?" >> "$M/log/$p" ) & done; wait
bad=0
for p; do p=${p#layar-}; f=$M/log/$p; if [ "$(tail -n 1 "$f")" = "keluar 0" ]; then echo "  MIPS layar-$p: $(grep -a lulus "$f" | tail -1)"; else bad=1; echo "GAGAL: MIPS layar-$p"; grep -av '^PCM\|^DAC\|^TLS' "$f" | tail -12 | cut -c1-300; fi; done
echo "jumlah: $(cat "$M"/log/* | grep -aoE '[0-9]+ lulus' | awk '{s += $1} END {print s}') pemeriksaan layar lulus sebagai kode MIPS"; exit $bad
