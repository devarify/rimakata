#!/bin/bash
# Semua pengujian, berjalan bersamaan. run.sh <folder program>
# Dengan SHOTS=<folder> gambar tiap layar disimpan di sana, bahan untuk tools/buat_gambar.py.
cd "$(dirname "$0")/.."; B=$1; L=$B/log; mkdir -p "$L"; rm -f "$L"/*
job() { n=$1; shift; ( "$@" > "$L/$n" 2>&1; echo "keluar $?" >> "$L/$n" ) & }
M=tests/contoh
export PATH="$PWD/tests/alat:$PATH"
job inti "$B/test_core" "$M"
for p in baca rusak jejak; do job "gambar-$p" "$B/test_cover" tests/gambar $p; done
for p in basic bad storm units sleep tune bluetooth usb charge gapless clocks; do job "pemutar-$p" "$B/test_player" $p; done
job bluetooth bash tests/bt.sh
job jaringan bash tests/net.sh "$B/test_net"
for p in shots play lyrics browse disc resume card net power careful info share moment silent rim eq shareweb usb warna tidur baterai isi telinga volume cari lanjut silang tambahan nirkabel privasi kunci; do job "layar-$p" bash tests/ui.sh "$B/sim" $p 0 "$SHOTS"; done
for s in 1 2; do job "layar-acak-$s" bash tests/ui.sh "$B/sim" wild $s; done
wait
bad=0
for f in "$L"/*; do
    if [ "$(tail -n 1 "$f")" = "keluar 0" ]; then grep -h lulus "$f"; else bad=1; echo "--- $(basename "$f")"; grep -v '^PCM\|^TLS\|^DAC' "$f" | tail -n 25; fi
done
echo "jumlah: $(cat "$L"/* | grep -oE '[0-9]+ lulus' | awk '{s += $1} END {print s}') pemeriksaan lulus"
exit $bad
