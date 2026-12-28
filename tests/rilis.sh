#!/bin/bash
# rilis.sh: the tools that make a release and look it over (tools/buat_terbaru.py, tools/cek_rilis.py), in a repository of their own.
# What gets past them wrongly is refused by every Disc.
T=$(cd "$(dirname "$0")/../tools" && pwd); R=$(mktemp -d /tmp/rimakata-rilis-XXXXXX); lulus=0; gagal=0; cd "$R" || exit 2
ok() { if eval "$2"; then lulus=$((lulus + 1)); else gagal=$((gagal + 1)); echo "GAGAL: $1: $(tail -2 "$R/keluar" 2>/dev/null)"; fi; }
key() { openssl ecparam -name prime256v1 -genkey -noout -out "$1.pem" 2>/dev/null; openssl ec -in "$1.pem" -pubout -out "$1.pub" 2>/dev/null; }
sign() { python3 -I "$T/buat_terbaru.py" "$1" "${2:-$R/kunci.pem}" "$R/assets/pembaruan.pub" "$R/dist" > "$R/keluar" 2>&1; }
pack() { python3 -I - <<'PY'
import pathlib, zipfile
with zipfile.ZipFile("dist/rimakata.zip", "w") as z:
    for f in sorted(pathlib.Path("dist/apps/rimakata").iterdir()): z.write(f, f"apps/rimakata/{f.name}")
PY
}
commit() { git add -A > /dev/null 2>&1; git -c user.name=uji -c user.email=uji@contoh commit -qm "$1"; }
check() { python3 -I "$T/cek_rilis.py" "$@" > "$R/keluar" 2>&1; }
# In front of every case: 1.6.0, made as it should be.
fresh() { git reset -q --hard rilis; git clean -qfd; }

mkdir -p assets dist/apps/rimakata; key kunci; key lain; cp kunci.pub assets/pembaruan.pub; git init -q .; git config core.autocrlf false
printf '*.pem\n*.pub\n!assets/*.pub\nkeluar\n' > .gitignore; printf 'VERSION := 1.6.0\n' > Makefile
printf 'program Rimakata 1.6.0 \001\002' > dist/apps/rimakata/rimakata; printf '#!/bin/sh\necho wifi\n' > dist/apps/rimakata/wifi.sh; echo izin > dist/apps/rimakata/LISENSI.txt; pack

ok "daftar dibuat dan ditandatangani" 'sign 1.6.0 && [ "$(head -1 dist/terbaru)" = "Rimakata 1.6.0" ] && [ $(wc -l < dist/terbaru) = 5 ]'
tail -1 dist/terbaru | cut -c7- | base64 -d > tanda; head -4 dist/terbaru > isi; ok "tanda tangannya sah menurut openssl" 'openssl dgst -sha256 -verify kunci.pub -signature tanda isi > /dev/null'; rm -f tanda isi
cp dist/terbaru dulu; ok "tidak ada yang berubah: daftarnya tetap" 'sign 1.6.0 && cmp -s dulu dist/terbaru'
ok "tanpa kunci: diberi tahu, dan daftarnya tetap" 'echo x >> dist/apps/rimakata/wifi.sh; sign 1.6.0 "$R/tidak-ada.pem" && grep -q "TIDAK diperbarui" keluar && cmp -s dulu dist/terbaru'
ok "file berubah: ditandatangani lagi" 'sign 1.6.0 && ! cmp -s dulu dist/terbaru'
cp dist/terbaru dulu; ok "kunci yang bukan pasangannya: gagal, dan daftarnya tetap" '! sign 1.6.1 "$R/lain.pem" && cmp -s dulu dist/terbaru'
ok "nama yang tidak akan diterima" 'touch "dist/apps/rimakata/dua kata"; ! sign 1.6.0; rm "dist/apps/rimakata/dua kata"; cmp -s dulu dist/terbaru'
for v in 1.6 1.6.0-beta v1.6.0 1.6.0.1; do ok "versi $v ditolak" "! sign $v && cmp -s dulu dist/terbaru"; done
rm -f dulu; pack; commit satu; git tag rilis; git update-ref refs/remotes/origin/main HEAD

ok "rilis yang benar" 'check && grep -q "1.6.0" keluar && grep -q "3 file" keluar'
fresh; ok "yang belum di-commit tidak dihitung" 'echo lupa >> dist/apps/rimakata/wifi.sh; check'
fresh; echo lupa >> dist/apps/rimakata/wifi.sh; commit x; ok "file berubah sesudah ditandatangani" '! check && grep -q "wifi.sh" keluar'
fresh; sed -i 's/1.6.0/1.6.1/' dist/terbaru; commit x; ok "daftar diubah dengan tangan" '! check && grep -q "tanda tangan" keluar'
fresh; echo 'VERSION := 1.6.1' > Makefile; commit x; ok "versi di Makefile lain" '! check && grep -q "Makefile" keluar'
fresh; echo 'program Rimakata 1.5.9' > dist/apps/rimakata/rimakata; pack; sign 1.6.0; commit x; ok "programnya versi lain" '! check && grep -q "program" keluar'
fresh; echo baru > dist/apps/rimakata/icon.png; commit x; ok "file yang tidak ada di daftar" '! check && grep -q "icon.png" keluar'
fresh; git rm -q dist/apps/rimakata/LISENSI.txt; commit x; ok "file di daftar yang tidak ikut" '! check && grep -q "LISENSI.txt" keluar'
fresh; git rm -q dist/terbaru; commit x; ok "tanpa daftar" '! check && grep -q "terbaru" keluar'
fresh; echo baru >> dist/apps/rimakata/wifi.sh; sign 1.6.0; commit x; ok "zip yang tertinggal" '! check && grep -q "zip" keluar'
fresh; echo baru >> dist/apps/rimakata/wifi.sh; pack; sign 1.6.0; commit x; ok "isi baru dengan versi lama: tidak akan ditawarkan ke siapa pun" '! check && grep -q "sudah terbit" keluar'
fresh; echo 'VERSION := 1.6.1' > Makefile; printf 'program Rimakata 1.6.1' > dist/apps/rimakata/rimakata; pack; sign 1.6.1; commit x; ok "versi berikutnya" 'check && grep -q "1.6.1" keluar'
fresh; echo 'VERSION := 1.5.9' > Makefile; printf 'program Rimakata 1.5.9' > dist/apps/rimakata/rimakata; pack; sign 1.5.9; commit x; ok "versi yang mundur" '! check && grep -q "sudah terbit" keluar'
# Git may turn the ends of lines around on the way: then the Disc gets other bytes than those that were signed.
fresh; printf '#!/bin/sh\r\necho wifi\r\n' > dist/apps/rimakata/wifi.sh; pack; sign 1.6.0; printf '* text=auto eol=lf\n' > .gitattributes; commit x; ok "akhir baris yang diubah Git" '! check && grep -q "wifi.sh" keluar'

# What a server gives, as the Disc asks for it.
fresh; cp -r dist layan; (cd layan && exec python3 -I -c 'import functools, http.server as h
class Q(h.SimpleHTTPRequestHandler):
    def log_message(self, *a): pass
s = h.ThreadingHTTPServer(("127.0.0.1", 0), Q); open("../port", "w").write(str(s.server_address[1])); s.serve_forever()') & server=$!
for i in $(seq 100); do [ -s port ] && break; sleep 0.05; done; P=http://127.0.0.1:$(cat port)
ok "yang dilayani sama dengan yang di-commit" 'check $P && grep -q "3 file" keluar'
echo x >> layan/apps/rimakata/wifi.sh; ok "satu file di sana lain" '! check $P && grep -q "wifi.sh" keluar'
cp dist/apps/rimakata/wifi.sh layan/apps/rimakata/; sed -i 's/ LISENSI/ LISENSJ/' layan/terbaru; ok "daftar di sana lain" '! check $P && grep -q "tanda tangan" keluar'
rm layan/terbaru; ok "daftar di sana tidak ada" '! check $P && grep -q "terbaru" keluar'
kill $server; ok "server tidak menjawab" '! check http://127.0.0.1:1'
cd /; rm -rf "$R"; echo "rilis: $lulus lulus, $gagal gagal"; [ $gagal = 0 ]
