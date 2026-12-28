#!/bin/bash
# bt.sh [file]: the real src/bt.sh with stand-ins for the firmware's programs. It works in /tmp/rimakata-bt, so one at a time.
# The file appears when the checks that measure time are over: until then the computer should have nothing else to do.
cd "$(dirname "$0")/.."; R=$(mktemp -d /tmp/rimakata-ujibt-XXXXXX); mkdir -p "$R/bin" "$R/rfkill/rfkill0" "$R/rfkill/rfkill1"; export R
good=0; bad=0
ok() { if eval "$2"; then good=$((good + 1)); else bad=$((bad + 1)); echo "GAGAL: $1"; fi; }
tool() { printf '#!/bin/bash\n%s\n' "$2" > "$R/bin/$1"; chmod +x "$R/bin/$1"; }
echo wlan > "$R/rfkill/rfkill0/type"; echo phy0 > "$R/rfkill/rfkill0/name"; echo 1 > "$R/rfkill/rfkill0/state"
echo bluetooth > "$R/rfkill/rfkill1/type"; echo bt_power > "$R/rfkill/rfkill1/name"; echo 0 > "$R/rfkill/rfkill1/state"; touch "$R/patch.hcd"
# Time runs about seven times faster here: a pause of 0.2 s takes 0.03 s.
tool sleep '/bin/sleep $(awk "BEGIN{print $1 * 0.15}")'
tool pidof '[ -f "$R/dipakai" ]'
# With "cepat" it can send the firmware at full speed, as some versions can; with "cepat-rusak" it says so, but then nothing comes of it.
tool brcm_patchram_plus 'case "$*" in *--help*) [ -f "$R/bantuan-macet" ] && exec /bin/sleep 60; printf "Usage: brcm_patchram_plus:\n\t<--patchram patchram_file>\n"; [ -f "$R/cepat" ] && printf "\t<--use_baudrate_for_download> - Uses the\n\t\tbaudrate for downloading the firmware\n"; exit 0;; esac
echo "$*" >> "$R/pemuat"; case "$*" in *use_baudrate*) [ -f "$R/cepat" ] || exit 1; [ -f "$R/cepat-rusak" ] && { trap "exit 0" TERM; while :; do /bin/sleep 0.05; done; };; esac
[ -f "$R/patch-rusak" ] && exit 1; touch "$R/pengendali"; trap "rm -f $R/pengendali; exit 0" TERM; while :; do /bin/sleep 0.05; done'
# The kernel gives a chip that doesn't answer ten seconds. "bisu" says after which way it is like that: cepat or semua.
tool hciconfig '[ "$2" = down ] && exit 0; [ -f "$R/pengendali" ] || exit 1; case "$(cat "$R/bisu" 2>/dev/null)" in semua) exec /bin/sleep 61;; cepat) tail -n 1 "$R/pemuat" | grep -q use_baudrate && exec /bin/sleep 61;; esac; exit 0'
tool bluetoothd '[ -f "$R/layanan-rusak" ] && exit 1; touch "$R/layanan"; trap "rm -f $R/layanan; exit 0" TERM; while :; do /bin/sleep 0.05; done'
tool bluealsa 'if [ "$1" = --help ]; then [ -f "$R/versi" ] && cat "$R/versi"; exit 0; fi; echo "$*" > "$R/bluealsa"; [ -f "$R/bandel" ] && trap "" TERM || trap "exit 0" TERM; while :; do /bin/sleep 0.05; done'
# As in BlueZ 5.54: with --timeout it stays until the time is over, without it leaves after its answer.
tool bluetoothctl 'most=0; while [ "${1#--}" != "$1" ]; do [ "$1" = --timeout ] && most=$2; shift 2; done; [ -t 0 ] && exit 9; a=$2
[ $most = 0 ] || trap "sleep $most" EXIT
[ "$1" = "$(cat "$R/macet" 2>/dev/null)" ] && { echo $$ > "$R/macet-pid"; exec /bin/sleep 60; }
case $1 in show) [ -f "$R/layanan" ] && echo "Controller 11:22:33:44:55:66 Disc";;
paired-devices) echo "Device AA:BB:CC:00:00:01 Headphone Biru"; for f in "$R"/pasang-*; do [ -f "$f" ] && echo "Device ${f##*-} Baru"; done;;
devices) printf "Device AA:BB:CC:00:00:01 Headphone Biru\nDevice AA:BB:CC:00:00:02 Speaker\tBaru\nDevice AA:BB:CC:00:00:03 \nNew line\n";;
info) if [ $a = AA:BB:CC:00:00:01 ] || [ -f "$R/pasang-$a" ]; then echo "	Paired: yes"; else echo "	Paired: no"; fi; [ -f "$R/sambung-$a" ] && echo "	Connected: yes";;
pair) echo "pair $a" >> "$R/catatan"; [ $a = AA:BB:CC:00:00:03 ] || touch "$R/pasang-$a";;
connect) sleep 2; echo "connect $a" >> "$R/catatan"; [ -f "$R/jauh" ] && exit 1; touch "$R/sambung-$a"; if [ -f "$R/tanpa-suara" ]; then read n < "$R/tanpa-suara"; [ $n -gt 1 ] && echo $((n - 1)) > "$R/tanpa-suara" || rm "$R/tanpa-suara"; else touch "$R/suara-$a"; fi;;
power) [ -s "$R/bluealsa" ] || touch "$R/radio-duluan";; disconnect) rm -f "$R/sambung-$a" "$R/suara-$a";; esac'
echo "61 61" > "$R/keras"
tool bluealsa-cli '[ -s "$R/bluealsa" ] || exit 1; case $1 in list-pcms) for f in "$R"/suara-*; do [ -f "$f" ] && echo "/org/bluealsa/hci0/dev_$(echo ${f##*-} | tr : _)/a2dpsrc/sink"; done; exit 0;;
volume) [ -n "$3" ] && echo "$3 ${4:-$3}" > "$R/keras" || { read a b < "$R/keras"; echo "Volume: L: $a R: $b"; };; mute) echo "$3" > "$R/senyap";; esac'
cat > "$R/tiruan" <<E
patch=$R/patch.hcd; bluez=$R/bin/bluetoothd; rfkills=$R/rfkill; patience=2; quick=3; usual=5; PATH=$R/bin:\$PATH
E
bt() { RIMAKATA_BT_TEST="$R/tiruan" timeout 20 sh src/bt.sh "$@"; }
running() { pgrep -f "$R/bin/$1" > /dev/null; }
# took <ms on the Disc> <command>: it succeeds, and in less than that. A busy computer can only make it longer, so the best
# of three counts; $first is what brings back the state before each of them.
took() { most=$1; shift; for try in 1 2 3; do eval "$first" > /dev/null; t0=$(date +%s%N); "$@" > /dev/null; code=$?; t=$((($(date +%s%N) - t0) / 150000)); [ $code = 0 ] && [ $t -lt $most ] && return 0; echo "$* : kode $code, $t ms"; done; return 1; }
[ -d /tmp/rimakata-bt ] && { echo "/tmp/rimakata-bt sudah ada"; exit 1; }

# First what measures time.
printf "Usage:\n  -h, --help\t\tprint this help and exit\n  --a2dp-force-mono\tforce\n  --a2dp-keep-alive=SEC\tkeep A2DP transport alive\n" > "$R/versi"; ok "aliran ditahan sebentar, nama lama" 'first="bt off" took 12000 bt on && grep -q -- " --a2dp-keep-alive=20$" $R/bluealsa && bt off'; rm -f "$R/versi" "$R/bluealsa"
rm -f "$R/pemuat"; ok "menyala" 'bt on > $R/jawab && running bluetoothd && running bluealsa && running brcm_patchram_plus && [ "$(cat $R/rfkill/rfkill1/state)" = 1 ]'
ok "hanya sakelar Bluetooth" '[ "$(cat $R/rfkill/rfkill0/state)" = 1 ] && grep -q "profile=a2dp-source" $R/bluealsa'
ok "menyala dua kali tidak menggandakan" 'bt on && [ $(pgrep -fc "$R/bin/bluealsa") = 1 ]'
ok "BlueALSA siap sebelum radio" '[ ! -f $R/radio-duluan ]'
ok "yang dikenal langsung tersambung, tanpa menunggu percuma" 'first="bt disconnect AA:BB:CC:00:00:01" took 12000 bt connect AA:BB:CC:00:00:01 && ! grep -q "^pair" $R/catatan'
ok "daftar tanpa menunggu percuma" 'took 2900 bt list'
ok "sudah tersambung: langsung siap" 'took 2900 bt connect AA:BB:CC:00:00:01'
[ -n "$1" ] && touch "$1"

ok "daftar" '[ "$(bt list)" = "$(printf "AA:BB:CC:00:00:01\tpaired\tHeadphone Biru")" ]'
bt scan > "$R/hasil"; ok "pencarian" '[ $(wc -l < $R/hasil) = 3 ] && grep -q "$(printf "^AA:BB:CC:00:00:02\t-\tSpeaker Baru$")" $R/hasil'
ok "volume BlueALSA dinaikkan dan tidak bisu" '[ "$(cat $R/keras)" = "96 96" ] && [ "$(cat $R/senyap)" = n ]'
ok "tersambung lagi: volume lama tetap diingat" 'bt connect AA:BB:CC:00:00:01 | grep -q "stream ready" && bt disconnect AA:BB:CC:00:00:01; [ "$(cat $R/keras)" = "61 61" ]'
echo 1 > "$R/tanpa-suara"; ok "tersambung tanpa jalur suara: dicoba lagi" 'bt connect AA:BB:CC:00:00:01 | grep -q "second try" && [ -f $R/suara-AA:BB:CC:00:00:01 ]'; bt disconnect AA:BB:CC:00:00:01
echo 9 > "$R/tanpa-suara"; ok "tetap tanpa jalur suara: gagal, bukan pura-pura" 'bt connect AA:BB:CC:00:00:01 | grep -q "no way for the sound"'; rm -f "$R/tanpa-suara"; bt disconnect AA:BB:CC:00:00:01
mv "$R/bin/bluealsa-cli" "$R/simpan"; ok "tanpa bluealsa-cli tetap tersambung" 'bt connect AA:BB:CC:00:00:01 > /dev/null'; mv "$R/simpan" "$R/bin/bluealsa-cli"; bt disconnect AA:BB:CC:00:00:01
ok "yang baru dipasangkan dulu" 'bt connect AA:BB:CC:00:00:02 && [ "$(tail -n 2 $R/catatan | head -n 1)" = "pair AA:BB:CC:00:00:02" ]'
ok "yang menolak gagal" '! bt connect AA:BB:CC:00:00:03 > /dev/null'
bt disconnect AA:BB:CC:00:00:01; touch "$R/jauh"; ok "di luar jangkauan: gagal" '! bt connect AA:BB:CC:00:00:01 > /dev/null'; rm -f "$R/jauh"
echo info > "$R/macet"; ok "perintah yang macet dihentikan" '! bt connect AA:BB:CC:00:00:01 > /dev/null && [ -s $R/macet-pid ] && ! kill -0 $(cat $R/macet-pid) 2> /dev/null'; rm -f "$R/macet"
ok "putus" 'bt disconnect AA:BB:CC:00:00:01; [ ! -f $R/sambung-AA:BB:CC:00:00:01 ]'
bt connect AA:BB:CC:00:00:01 > /dev/null; ok "mati bersih" 'bt off && [ "$(cat $R/keras)" = "61 61" ] && ! running bluetoothd && ! running bluealsa && ! running brcm_patchram_plus && [ ! -d /tmp/rimakata-bt ] && [ "$(cat $R/rfkill/rfkill1/state)" = 0 ]'
ok "mati dua kali" 'bt off'
ok "BlueALSA lama: tanpa pilihan yang tidak dikenal" '! grep -q keep-alive $R/bluealsa'
printf "Usage:\n  --keep-alive=SEC\tkeep Bluetooth transport alive\n" > "$R/versi"; ok "aliran ditahan sebentar, nama baru" 'bt on && grep -q -- " --keep-alive=20$" $R/bluealsa && bt off'; rm -f "$R/versi"
touch "$R/bandel"; ok "yang bandel dihentikan juga" 'bt on && bt off && ! running bluealsa'; rm -f "$R/bandel"
ok "pemuat tanpa cara cepat: tidak diberi pilihan asing" '[ $(wc -l < $R/pemuat) -ge 1 ] && ! grep -q use_baudrate $R/pemuat'
touch "$R/cepat"; rm -f "$R/pemuat"; ok "pemuat dengan cara cepat" 'bt on $R/pelan > $R/jawab && [ $(wc -l < $R/pemuat) = 1 ] && grep -q -- "--use_baudrate_for_download" $R/pemuat && grep -q "loader [0-9]* s, quick, service" $R/jawab && [ ! -e $R/pelan ] && bt off'
touch "$R/cepat-rusak"; rm -f "$R/pemuat"; ok "cara cepat gagal: cara lama, dan itu diingat" 'bt on $R/pelan > $R/jawab && [ $(wc -l < $R/pemuat) = 2 ] && ! tail -n 1 $R/pemuat | grep -q use_baudrate && [ $(pgrep -fc "$R/bin/brcm_patchram_plus") = 1 ] && grep -q "the quick way failed" $R/jawab && [ -e $R/pelan ] && bt off'
rm -f "$R/pemuat"; ok "sesudah itu langsung cara lama" 'bt on $R/pelan > $R/jawab && [ $(wc -l < $R/pemuat) = 1 ] && ! grep -q use_baudrate $R/pemuat && bt off'; rm -f "$R/pelan"
rm -f "$R/cepat-rusak" "$R/pemuat"; touch "$R/layanan-rusak"; ok "cara cepat jalan, tetapi sesudahnya gagal: itu juga diingat" '! bt on $R/pelan > $R/jawab; bt off; grep -q "service ended, quick" $R/jawab && [ -e $R/pelan ]'
ok "jadi berikutnya cara lama, dan gagalnya bukan karena itu" '! bt on $R/pelan > $R/jawab; bt off; [ $(wc -l < $R/pemuat) = 2 ] && ! tail -n 1 $R/pemuat | grep -q use_baudrate && grep -qx "service ended" $R/jawab'; rm -f "$R/layanan-rusak" "$R/pelan"; touch "$R/cepat-rusak"
echo show > "$R/macet"; ok "layanan yang tidak menjawab: gagal, tanpa menunggu semenit" '! bt on > $R/jawab; bt off; grep -q "no adapter" $R/jawab'; rm -f "$R/macet"
touch "$R/patch-rusak"; rm -f "$R/pemuat"; ok "dua-duanya gagal: jujur, dan cara cepat tidak diulang terus" '! bt on $R/pelan > $R/jawab; bt off; [ $(wc -l < $R/pemuat) = 2 ] && grep -q "no controller" $R/jawab && [ -e $R/pelan ] && [ ! -d /tmp/rimakata-bt ]'; rm -f "$R/patch-rusak" "$R/pelan"
ok "ingatan yang tidak bisa ditulis tidak menggagalkan apa pun" 'bt on $R/tidak/ada > $R/jawab 2> $R/keluhan && running bluealsa && grep -q "the quick way failed" $R/jawab && [ ! -s $R/keluhan ] && bt off'; bt off; rm -f "$R/cepat-rusak"
echo cepat > "$R/bisu"; rm -f "$R/pemuat"; ok "chip yang diam sesudah cara cepat: cara lama" 'bt on $R/pelan > $R/jawab && [ $(wc -l < $R/pemuat) = 2 ] && grep -q "the quick way failed" $R/jawab && [ -e $R/pelan ] && ! pgrep -f "^/bin/sleep 61" > /dev/null && bt off'; bt off; rm -f "$R/pelan" "$R/cepat"
echo semua > "$R/bisu"; ok "chip yang selalu diam: gagal, tanpa menunggu semenit" '! bt on $R/pelan > $R/jawab; bt off; grep -qx "no controller" $R/jawab && [ ! -e $R/pelan ]'; rm -f "$R/bisu"
touch "$R/bantuan-macet"; ok "pemuat yang tidak menjawab tidak menahan apa pun" 'bt on > $R/jawab && running bluealsa && ! running "brcm_patchram_plus --help" && bt off'; rm -f "$R/bantuan-macet"
touch "$R/patch-rusak"; ok "pemuat gagal" '! bt on > /dev/null; bt off; [ ! -d /tmp/rimakata-bt ]'; rm -f "$R/patch-rusak"
touch "$R/dipakai"; ok "dipakai pemutar bawaan: tidak diganggu" '[ "$(bt on)" = busy ] && ! running bluealsa'; rm -f "$R/dipakai"
rm -f "$R/patch.hcd"; ok "tanpa file firmware" '! bt on > /dev/null'
ok "perintah asing" '! bt hapus'
bt off; for p in bluealsa bluetoothd brcm_patchram_plus; do running $p && { echo "GAGAL: $p tertinggal"; bad=$((bad + 1)); pkill -9 -f "$R/bin/$p"; }; done
rm -rf "$R"; echo "bluetooth: $good lulus, $bad gagal"; [ $bad = 0 ]
