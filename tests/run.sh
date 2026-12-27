#!/bin/bash
# Semua pengujian, berjalan bersamaan. run.sh <folder program>
cd "$(dirname "$0")/.."; B=$1; L=$B/log; mkdir -p "$L"; rm -f "$L"/*
job() { n=$1; shift; ( "$@" > "$L/$n" 2>&1; echo "keluar $?" >> "$L/$n" ) & }
job inti "$B/test_core"
for p in basic bad storm units sleep; do job "pemutar-$p" "$B/test_player" $p; done
job pemutar-ms env FAKE_SEEK=ms FAKE_DURATION=ms "$B/test_player" units
job pemutar-tanpa-lompat env FAKE_SEEK=none "$B/test_player" units
job jaringan bash tests/net.sh "$B/test_net"
for p in shots play resume card net power; do job "layar-$p" bash tests/ui.sh "$B/sim" $p 0 "$SHOTS"; done
for s in 1 2; do job "layar-acak-$s" bash tests/ui.sh "$B/sim" wild $s; done
wait
bad=0
for f in "$L"/*; do
    if [ "$(tail -n 1 "$f")" = "keluar 0" ]; then grep -h lulus "$f"; else bad=1; echo "--- $(basename "$f")"; grep -v '^PCM\|^TLS\|^DAC' "$f" | tail -n 25; fi
done
echo "jumlah: $(cat "$L"/* | grep -oE '[0-9]+ lulus' | awk '{s += $1} END {print s}') pemeriksaan lulus"
exit $bad
