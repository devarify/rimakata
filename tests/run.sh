#!/bin/bash
# Semua pengujian, berjalan bersamaan. run.sh <folder program>
# Dengan SHOTS=<folder> gambar tiap layar disimpan di sana, bahan untuk tools/buat_gambar.py.
cd "$(dirname "$0")/.."; B=$1; L=$B/log; mkdir -p "$L"; rm -f "$L"/* "$B/lama" "$B/waktu-diukur"
# Paling banyak dua bagian per inti prosesor. Kalau lebih, pemeriksaan yang mengukur waktu hanya mengukur antreannya.
most=${MOST:-$(($(nproc) * 2))}
job() {
    n=$1; shift
    while [ "$(jobs -rp | wc -l)" -ge "$most" ]; do sleep 0.1; done
    ( t=$SECONDS; "$@" > "$L/$n" 2>&1; echo "keluar $?" >> "$L/$n"; echo "$((SECONDS - t)) s $n" >> "$B/lama" ) &
}
export PATH="$PWD/tests/alat:$PATH"
# Yang ini mengukur waktu di awal, jadi yang lain menunggu sampai itu selesai.
job bluetooth bash tests/bt.sh "$B/waktu-diukur"
job laju bash tests/ui.sh "$B/test_main" laju
for i in $(seq 200); do { [ -f "$B/waktu-diukur" ] || grep -qs ^keluar "$L/bluetooth"; } && grep -qs ^keluar "$L/laju" && break; sleep 0.1; done
# Yang terlama lebih dulu, dan pemutar di akhir, saat komputernya sudah lebih lega.
job jaringan bash tests/net.sh "$B/test_net"
job lirik-banyak bash tests/net.sh "$B/test_net" banyak
job lirik-banyak2 bash tests/net.sh "$B/test_net" banyak2
job pembaruan bash tests/net.sh "$B/test_update"
job rilis bash tests/rilis.sh
job inti "$B/test_core" tests/contoh
for s in 1 2; do job "layar-acak-$s" bash tests/ui.sh "$B/sim" wild $s; done
for p in panjang tempat sel privasi sumber resume silent shots power nirkabel disc share usb info layar net polos latar tidur play silang warna cari volume telinga lanjut tambahan kunci lyrics eq crossfeed browse pembuka tunggu baterai rim shareweb isi mati usai diam malam tangan kabel bantal tentang tentang2 serah serah2 jam jam2 baru sering folder urut urut2 urut3 urut4 nama pilah redup besar1 besar2 besar3 besar4 besar5 besar6 besar7 besar8 jari dobel nyaman nyaman2 nyaman3 geser macet unduh unduh2 unduh3 unduh4 kembali kembali2 kembali3 kembali4 alat sekaligus riwayat kenalan simpan simpan2 dsd huruf huruf2 huruf3 card careful moment; do job "layar-$p" bash tests/ui.sh "$B/sim" $p 0 "$SHOTS"; done
for p in utama buta mati tolak bandel lagi; do job "$p" bash tests/ui.sh "$B/test_main" $p; done
for p in rusak baca jejak; do job "gambar-$p" "$B/test_cover" tests/gambar $p; done
for p in jeda gapless dsd clocks bluetooth sigap halus usb lain sleep charge basic storm units tune bad; do job "pemutar-$p" "$B/test_player" $p; done
wait
bad=0
for f in "$L"/*; do
    if [ "$(tail -n 1 "$f")" = "keluar 0" ]; then grep -h lulus "$f"; else bad=1; echo "--- $(basename "$f")"; grep -v '^PCM\|^TLS\|^DAC' "$f" | tail -n 25; fi
done
echo "jumlah: $(cat "$L"/* | grep -oE '[0-9]+ lulus' | awk '{s += $1} END {print s}') pemeriksaan lulus; paling lama: $(sort -rn "$B/lama" | head -n 5 | paste -sd ,)"
exit $bad
