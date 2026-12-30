#!/bin/bash
# silang.sh <folder of an old release, built> <this version's test_main>: the old program fetches a release whose program is this version,
# and that goes on in its place, with what the old one left behind. Started by tools/periksa.sh silang.
cd "$(dirname "$0")/.."
if [ "$1" != di-dalam ]; then
    v=$(sed -n 's/^VERSION := //p' "$1/Makefile"); export PATH="$PWD/tests/alat:$PATH" LAMA=$1 BARU=$2 V=$v
    bash tests/ui.sh "bash tests/silang.sh di-dalam" lagi 2>&1 | grep -v '^PCM\|^DAC' | cut -c1-300; exit "${PIPESTATUS[0]}"
fi
R=$3; P=$4; CA=$5; mkdir -p "$R/dist/apps/rimakata" # from ui.sh: <part> <folder> <port> <certificate>
printf '#!/bin/sh\necho "$@" > %s/diberi\ncp -r %s/data %s/data-lama\nexec %s lagi %s %s %s baru\n' "$R" "$R" "$R" "$BARU" "$R" "$P" "$CA" > "$R/dist/apps/rimakata/rimakata"
python3 -I tools/buat_terbaru.py 99.1.0 "$R/kunci.pem" "$R/kunci.pub" "$R/dist"; printf 'Rumah\nrahasia123\n' > "$R/app/wifi.txt"; cp "$LAMA/b/pc/test_main" "$R/app/rimakata"
"$R/app/rimakata" lagi "$R" "$P" "$CA" lama; code=$?; echo "berakhir $code, diberi: $(cat "$R/diberi"), salah di $V: $(cat "$R/salah-di-anak")"
old=$R/data-lama; new=$R/data
echo "koleksi: $(head -1 "$old/koleksi"), $(wc -l < "$old/koleksi") baris; sekarang: $(head -1 "$new/koleksi"), $(wc -l < "$new/koleksi") baris"
echo "== data $V: $(ls "$old" | tr '\n' ' ')"; echo "== data sekarang: $(ls "$new" | tr '\n' ' ')"; diff "$old/terakhir" "$new/terakhir"; echo "== jejak"; grep -a 'Rimakata\|update\|songs\|started by\|reading\|closed' "$R/app/jejak.txt" | cut -c1-160
bad=0; ok() { "${@:2}" || { echo "GAGAL: $1"; bad=1; }; }
ok "keduanya berakhir rapi" [ $code = 0 ]; ok "tidak ada kesalahan di yang lama" [ "$(cat "$R/salah-di-anak")" = 0 ]
ok "kepala koleksi tetap" [ "$(head -1 "$new/koleksi")" = "rimakata-index 4" ]
# What 1.6.0 knew about a song, its first eleven columns, is all there still; and every song has its time.
songs() { grep '^/' "$1/koleksi" | cut -f1-11 | sort; }
ok "ada lagunya" [ -n "$(songs "$new")" ]; ok "yang diketahui versi lama masih ada" [ "$(songs "$old")" = "$(songs "$new")" ]
ok "tiap setelan versi lama masih sama" [ -z "$(grep -vxFf "$new/terakhir" "$old/terakhir")" ]
ok "kolom baru terisi" [ "$(grep '^/' "$new/koleksi" | awk -F'\t' 'NF < 13 || $12 < 1700000000' | wc -l)" = 0 ]
[ $bad = 0 ] && echo "SILANG LULUS: dari $V" || { echo "SILANG GAGAL: dari $V"; exit 1; }
