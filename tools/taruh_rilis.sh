#!/bin/bash
# taruh_rilis.sh: menaruh rimakata.zip dari commit ini di Releases, bila versinya belum ada di sana.
# GitHub menjalankannya sendiri (.github/workflows/rilis.yml) tiap kali dist/terbaru di main berubah. Disc yang memperbarui diri tidak
# lewat sini: ia tetap mengambil dari folder dist, jadi gagalnya langkah ini tidak menahan pembaruan siapa pun.
set -eu
alat=$(cd "$(dirname "$0")" && pwd); cd "$(git rev-parse --show-toplevel)"
versi=$(sed -n '1s/^Rimakata \([0-9.]\{5,\}\)$/\1/p' dist/terbaru); [ -n "$versi" ] || { echo "GAGAL: dist/terbaru tidak menyebut versinya"; exit 1; }
python3 -I "$alat/cek_rilis.py"
sementara=$(mktemp -d); trap 'rm -rf "$sementara"' EXIT; catatan=$sementara/catatan
case $(gh release view "v$versi" --json isDraft --jq .isDraft 2> /dev/null || echo "belum ada") in
false)
    gh release download "v$versi" --pattern rimakata.zip --dir "$sementara"
    cmp -s "$sementara/rimakata.zip" dist/rimakata.zip || { echo "GAGAL: zip $versi di Releases berbeda dari dist/rimakata.zip. Isi yang lain perlu nomor yang lain."; exit 1; }
    echo "Rimakata $versi sudah ada di Releases"; exit;;
true) gh release delete "v$versi" --yes; echo "yang tertinggal sebagai draf dihapus dulu";; # terputus di tengah unggahan
esac
python3 -I "$alat/catatan_rilis.py" "$versi" > "$catatan"
gh release create "v$versi" dist/rimakata.zip --target "$(git rev-parse HEAD)" --title "Rimakata $versi" --notes-file "$catatan" --latest
echo "Rimakata $versi ditaruh di Releases"
