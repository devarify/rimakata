#!/bin/bash
# rilis.sh: the tools that make a release and look it over (tools/buat_terbaru.py, tools/cek_rilis.py), in a repository of their own.
# What gets past them wrongly is refused by every Disc.
T=$(cd "$(dirname "$0")/../tools" && pwd); R=$(mktemp -d /tmp/rimakata-rilis-XXXXXX); lulus=0; gagal=0; cd "$R" || exit 2
ok() { if eval "$2"; then lulus=$((lulus + 1)); else gagal=$((gagal + 1)); echo "GAGAL: $1: $(tail -2 "$R/keluar" 2>/dev/null)"; fi; }
key() { openssl ecparam -name prime256v1 -genkey -noout -out "$1.pem" 2>/dev/null; openssl ec -in "$1.pem" -pubout -out "$1.pub" 2>/dev/null; }
sign() { python3 -I "$T/buat_terbaru.py" "$1" "${2:-$R/kunci.pem}" "$R/assets/pembaruan.pub" "$R/dist" "${3:-$R/assets/yang-baru.txt}" > "$R/keluar" 2>&1; }
# What came with one version, a feature in as many letters as are wanted.
news() { printf '\n%s\nclock\n' "$1"; for l in id en zh-Hans zh-Hant; do printf 'Jam %s|%s\n' "$l" "$(head -c "${2:-9}" /dev/zero | tr '\0' x)"; done; }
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
{ printf '# catatan yang tidak ikut\n'; news 1.6.1; news 1.6.0; news 1.5.9; } > assets/yang-baru.txt

ok "daftar dibuat dan ditandatangani" 'sign 1.6.0 && [ "$(head -1 dist/terbaru)" = "Rimakata 1.6.0" ] && [ $(grep -vc "^#+" dist/terbaru) = 5 ]'
ok "yang baru di versi itu dan sebelumnya ikut, sesudahnya tidak" '[ "$(grep "^#+" dist/terbaru | grep -v Jam | tr -d "\n")" = "#+1.6.0#+clock#+1.5.9#+clock" ] && grep -q "^#+Jam zh-Hant|xxxxxxxxx$" dist/terbaru && ! grep -q catatan dist/terbaru'
tail -1 dist/terbaru | cut -c7- | base64 -d > tanda; head -n -1 dist/terbaru > isi; ok "tanda tangannya sah menurut openssl" 'openssl dgst -sha256 -verify kunci.pub -signature tanda isi > /dev/null'; rm -f tanda isi
cp dist/terbaru dulu; ok "tidak ada yang berubah: daftarnya tetap" 'sign 1.6.0 && cmp -s dulu dist/terbaru'
ok "tanpa kunci: diberi tahu, dan daftarnya tetap" 'echo x >> dist/apps/rimakata/wifi.sh; sign 1.6.0 "$R/tidak-ada.pem" && grep -q "TIDAK diperbarui" keluar && cmp -s dulu dist/terbaru'
ok "file berubah: ditandatangani lagi" 'sign 1.6.0 && ! cmp -s dulu dist/terbaru'
cp dist/terbaru dulu; ok "kunci yang bukan pasangannya: gagal, dan daftarnya tetap" '! sign 1.6.1 "$R/lain.pem" && cmp -s dulu dist/terbaru'
ok "nama yang tidak akan diterima" 'touch "dist/apps/rimakata/dua kata"; ! sign 1.6.0; rm "dist/apps/rimakata/dua kata"; cmp -s dulu dist/terbaru'
for v in 1.6 1.6.0-beta v1.6.0 1.6.0.1; do ok "versi $v ditolak" "! sign $v && cmp -s dulu dist/terbaru"; done
# Older versions take no list of more than 4096 bytes, so what came with an older one stays out when there is no room for all of it.
{ news 1.6.0; news 1.5.9 1000; news 1.5.8; } > panjang.txt; ok "yang tidak muat ditinggal seutuhnya" 'sign 1.6.0 "" "$R/panjang.txt" && grep -q "^#+1.6.0$" dist/terbaru && ! grep -q "^#+1.5" dist/terbaru && [ $(wc -c < dist/terbaru) -le 4000 ]'
cp dist/terbaru dulu; news 1.6.0 2000 > panjang.txt; ok "terlalu panjang untuk versinya sendiri: gagal, dan daftarnya tetap" '! sign 1.6.0 "" "$R/panjang.txt" && grep -q "terlalu panjang" keluar && cmp -s dulu dist/terbaru'
ok "tanpa ringkasan: daftarnya tetap jadi" 'sign 1.6.0 "" "$R/tidak-ada.txt" && ! grep -q "^#" dist/terbaru && grep -q "belum menyebut" keluar'
rm -f panjang.txt; ok "daftar yang biasa lagi" 'sign 1.6.0 && grep -q "^#+1.6.0$" dist/terbaru'
rm -f dulu; pack; commit satu; git tag rilis; git update-ref refs/remotes/origin/main HEAD

ok "rilis yang benar" 'check && grep -q "1.6.0" keluar && grep -q "3 file" keluar'
fresh; ok "yang belum di-commit tidak dihitung" 'echo lupa >> dist/apps/rimakata/wifi.sh; check'
fresh; echo lupa >> dist/apps/rimakata/wifi.sh; commit x; ok "file berubah sesudah ditandatangani" '! check && grep -q "wifi.sh" keluar'
fresh; sed -i 's/1.6.0/1.6.1/' dist/terbaru; commit x; ok "daftar diubah dengan tangan" '! check && grep -q "tanda tangan" keluar'
fresh; news 1.5.9 > assets/yang-baru.txt; sign 1.6.0; commit x; ok "tidak ada kabar apa yang baru di versi itu" '! check && grep -q "yang-baru.txt" keluar'
fresh; { head -n -1 dist/terbaru; for i in $(seq 60); do echo "#+ $(head -c 60 /dev/zero | tr '\0' x)"; done; } > isi; { cat isi; printf 'tanda %s\n' "$(openssl dgst -sha256 -sign kunci.pem isi | base64 -w0)"; } > dist/terbaru; rm isi; commit x; ok "daftar yang terlalu panjang untuk versi lama" '! check && grep -q "terlalu panjang" keluar'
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
cp dist/terbaru layan/; ok "yang di Releases sama" 'check $P $P/rimakata.zip && grep -q "Releases" keluar'
echo x > layan/lain.zip; ok "yang di Releases lain" '! check $P $P/lain.zip && grep -q "Releases" keluar'; ok "belum ada di Releases" '! check $P $P/belum.zip && grep -q "Releases" keluar'
# How often each version was downloaded, as GitHub tells it.
echo '[{"tag_name": "v1.6.1", "assets": [{"name": "rimakata.zip", "download_count": 12}, {"name": "lain.txt", "download_count": 900}]}, {"tag_name": "v1.6.0", "assets": []}]' > layan/daftar.json
ok "jumlah unduhan" 'python3 -I "$T/unduhan.py" $P/daftar.json > keluar && grep -q "1.6.1 *12" keluar && grep -q "1.6.0 *0" keluar && grep -q "jumlah *12" keluar && ! grep -q 9 keluar'
kill $server; ok "server tidak menjawab" '! check http://127.0.0.1:1'; ok "jumlah unduhan tanpa jaringan" '! python3 -I "$T/unduhan.py" http://127.0.0.1:1/x > keluar 2>&1 && ! grep -q Traceback keluar'

# What GitHub does with a new version, with a gh that only writes down what it is told: .github/workflows/rilis.yml runs this.
fresh; A=$R.alat; mkdir "$A"; cat > "$A/gh" <<'G'
#!/bin/bash
a=$(dirname "$0"); echo "$*" >> "$a/dipanggil"; [ "$1 $2" = "release view" ] && { [ -f "$a/$3" ] || exit 1; cat "$a/$3"; exit; }; [ -f "$a/rusak" ] && exit 1
[ "$1 $2" = "release delete" ] && { rm "$a/$3"; exit; }; [ "$1 $2" = "release download" ] && { while [ "$1" != --dir ]; do shift; done; cp "$a/zip" "$2/rimakata.zip"; exit; }
[ "$1 $2" = "release create" ] && cp "$4" "$a/zip" && echo false > "$a/$3"; while [ $# -gt 0 ]; do [ "$1" = --notes-file ] && cp "$2" "$a/catatan"; shift; done
G
chmod +x "$A/gh"; put() { PATH=$A:$PATH bash "$T/taruh_rilis.sh" > keluar 2>&1; }
ok "versi baru ditaruh di Releases" 'put && grep -q "^release create v1.6.0 dist/rimakata.zip --target $(git rev-parse HEAD) " "$A/dipanggil" && cmp -s "$A/zip" dist/rimakata.zip'
ok "dengan apa yang baru di situ saja" 'grep -q "^- \*\*Jam id\*\*: xxxxxxxxx$" "$A/catatan" && grep -q "^- \*\*Jam en\*\*" "$A/catatan" && [ $(grep -c "^- " "$A/catatan") = 2 ] && ! grep -q "clock\|1.5.9\|zh-" "$A/catatan" && grep -q "Cek pembaruan" "$A/catatan"'
ok "yang sudah ada dibiarkan" 'put && [ $(grep -c "release create" "$A/dipanggil") = 1 ] && grep -q "sudah ada" keluar'
echo true > "$A/v1.6.0"; ok "yang tertinggal sebagai draf dibuat ulang" 'put && [ $(grep -c "release create" "$A/dipanggil") = 2 ] && [ "$(cat "$A/v1.6.0")" = false ]'
echo lain > "$A/zip"; ok "isi yang berbeda dengan nomor yang sama: kelihatan" '! put && [ $(grep -c "release create" "$A/dipanggil") = 2 ] && grep -q "berbeda" keluar'
rm "$A/v1.6.0" "$A/dipanggil"; touch "$A/rusak"; ok "GitHub menolak: kelihatan" '! put'; rm "$A/rusak"
fresh; echo x >> dist/apps/rimakata/wifi.sh; commit x; rm -f "$A/dipanggil"; ok "rilis yang salah tidak ditaruh" '! put && [ ! -f "$A/dipanggil" ]'; rm -rf "$A"
cd /; rm -rf "$R"; echo "rilis: $lulus lulus, $gagal gagal"; [ $gagal = 0 ]
