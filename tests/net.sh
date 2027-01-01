#!/bin/bash
# net.sh <program> [wifi|wifi2|banyak|banyak2|terjemah|terjemah2|terjemah3|terjemah4|terjemah5]: runs test_net or test_update with a local server and pretend Wi-Fi tools. All those
# parts but wifi and wifi2 have a pretend wifi.sh as well, so they needn't wait for the others.
simple=$2; [[ $2 == wifi* ]] && simple=
[ -n "$simple" ] || exec 9> /tmp/rimakata-net.kunci; [ -n "$simple" ] || flock 9 # both use the real wifi.sh, and that has one folder for the whole computer: one after the other
program=$1; R=$(mktemp -d /tmp/rimakata-net-XXXXXX); mkdir -p "$R/bin" "$R/musik"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -keyout "$R/ca.key" -out "$R/ca.pem" -days 30 -subj "/CN=Uji CA" 2>/dev/null
openssl req -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -keyout "$R/s.key" -out "$R/s.csr" -subj "/CN=localhost" 2>/dev/null
openssl x509 -req -in "$R/s.csr" -CA "$R/ca.pem" -CAkey "$R/ca.key" -CAcreateserial -days 30 -extfile <(echo "subjectAltName=DNS:localhost") -out "$R/s.pem" 2>/dev/null
openssl ecparam -name prime256v1 -genkey -noout -out "$R/kunci.pem" 2>/dev/null; openssl ec -in "$R/kunci.pem" -pubout -out "$R/kunci.pub" 2>/dev/null # for signing releases
export R
tool() { printf '#!/bin/bash\n%s\n' "$2" > "$R/bin/$1"; chmod +x "$R/bin/$1"; }
tool rfkill 'exit 0'
tool pidof '[ -f "$R/orang-lain" ] || pgrep -f "$R/bin/wpa_supplicant" > /dev/null' # orang-lain: somebody else has the radio
# di-udara dicari: the channels that the file in use asks for, or "semua". di-udara ketemu: which of its networks is found there: its number and the channel. di-udara daftar: all of them.
# saluran: "<MHz> [<ssid as the file has it>]", where the router is; without the name any network is the right one. Several rows: the strongest first.
cat > "$R/bin/di-udara" <<'E'
#!/bin/bash
{ cat "$R/saluran" 2>/dev/null || echo 2437; echo; echo .; cat "$R/dipakai.conf"; } | awk -v base="$(cat "$R/nomor")" -v what="$1" '
    !file { if ($0 == ".") file = 1; else if ($0 != "") { mhz[++routers] = $1; who[routers] = substr($0, length($1) + 2) } next }
    /^[ \t]*network=[{]/ { n++ }
    /^[ \t]*ssid=/ { name[n] = $0; sub(/^[ \t]*ssid=/, "", name[n]) }
    /^[ \t]*scan_freq=/ { only[n] = $0; sub(/^[ \t]*scan_freq=/, "", only[n]) }
    END {
        for (r = 1; r <= routers; r++) for (i = 1; i <= n && !found; i++) if ((who[r] == "" || name[i] == who[r]) && (only[i] == "" || only[i] == mhz[r])) { found = i; at = mhz[r] }
        for (i = 1; i <= n; i++) { if (only[i] == "") all = 1; else if (!(only[i] in seen)) { seen[only[i]] = 1; list = list " " only[i] }
            if (what == "daftar") printf "%d\t%s\tany\t%s\n", base + i - 1, name[i], i == found ? "[CURRENT]" : "" }
        if (what == "dicari") print (all || !n ? "semua" : substr(list, 2)); else if (what == "ketemu" && found) print base + found - 1, at }'
E
chmod +x "$R/bin/di-udara"
# wifi-kerja: what was asked of it, one row each. tolak-dekat: one that is too old for a channel in the file; rusak-sama-sekali: for any file. luput: the first look just misses the network.
# lama-mati: so many seconds until it is gone after it was told to end, and it answers nobody meanwhile.
tool wpa_supplicant 'while [ $# -gt 0 ]; do case $1 in -c) echo "$2" > "$R/dari"; cp "$2" "$R/dipakai.conf";; esac; shift; done
rm -f "$R/status-ke"; echo 0 > "$R/nomor"; echo "mulai $(di-udara dicari)" >> "$R/wifi-kerja"; [ -f "$R/tolak-dekat" ] && grep -q scan_freq= "$R/dipakai.conf" && exit 255; [ -f "$R/rusak-sama-sekali" ] && exit 255
echo $$ > "$R/radio"; trap "[ \$(cat $R/radio) = $$ ] && rm -f $R/radio; trap \"\" TERM; [ -f $R/lama-mati ] && /bin/sleep \$(cat $R/lama-mati); exit 0" TERM; while :; do /bin/sleep 0.05; done'
# nomor-lanjut: it numbers the networks on when it reads the file again. cari-lama: so many seconds for a list of networks.
# akhir-lama: so many seconds until it tells which networks it has, which is asked at the very end. tanpa-frekuensi: it can't tell on which channel it is.
# lambat: "<how many looks it takes> [<its state until then>]", where the network is found but slow to let anybody in.
tool wpa_cli 'while [ "${1#-}" != "$1" ]; do shift 2; done
work() { echo "$*" >> "$R/wifi-kerja"; }
[ -f "$R/radio" ] || exit 255 # there is nobody to ask
case $1 in ping) echo PONG;; scan) work cari; [ -f "$R/cari-lama" ] && /bin/sleep $(cat "$R/cari-lama"); echo OK;; reconnect) echo OK;;
list_networks) [ -f "$R/akhir-lama" ] && /bin/sleep $(cat "$R/akhir-lama"); echo "network id / ssid / bssid / flags"; di-udara daftar;;
reconfigure) [ -f "$R/nomor-lanjut" ] && echo $(($(cat "$R/nomor") + $(grep -c "network={" "$R/dipakai.conf"))) > "$R/nomor.baru" && mv "$R/nomor.baru" "$R/nomor"; cp "$(cat "$R/dari")" "$R/dipakai.conf" || { echo FAIL; exit; }; rm -f "$R/status-ke" "$R/luput"; work "ulang $(di-udara dicari)"; echo OK;;
reassociate) rm -f "$R/luput"; work "lagi $(di-udara dicari)"; echo OK;;
status) echo >> "$R/status-ke"; n=$(wc -l < "$R/status-ke"); [ $n = 1 ] && echo -n u >> "$R/ups"; read -r id f < <(di-udara ketemu); [ -f "$R/lambat" ] && read -r looks meanwhile < "$R/lambat"
if [ -f "$R/salah" ] || [ -f "$R/luput" ] || [ -z "$id" ] || [ $n -lt 2 ]; then printf "wpa_state=SCANNING\naddress=00:11:22:33:44:99\n"
elif [ $n -lt ${looks:-0} ]; then printf "wpa_state=%s\naddress=00:11:22:33:44:99\n" "${meanwhile:-SCANNING}"
else echo bssid=00:11:22:33:44:02; [ -f "$R/tanpa-frekuensi" ] || echo freq=$f; printf "ssid=Rumah\nid=%s\nmode=station\npairwise_cipher=CCMP\nkey_mgmt=WPA2-PSK\nwpa_state=COMPLETED\naddress=00:11:22:33:44:99\n" "$id"; fi;;
signal_poll) s=$(cat "$R/sinyal" 2>/dev/null || echo -55); [ "$s" = FAIL ] && echo FAIL || printf "RSSI=%s\nLINKSPEED=65\nNOISE=9999\nFREQUENCY=2437\n" "$s";;
scan_results) printf "bssid / frequency / signal level / flags / ssid\n00:11:22:33:44:01\t2412\t-70\t[WPA2-PSK-CCMP][ESS]\tRumah\n00:11:22:33:44:02\t2412\t-40\t[WPA2-PSK-CCMP][ESS]\tRumah\n00:11:22:33:44:03\t2412\t-50\t[ESS]\tCaf\\\\xc3\\\\xa9\n00:11:22:33:44:04\t2412\t-60\t[WPA2-PSK-CCMP][ESS]\t\\\\x00\\\\x00\n00:11:22:33:44:05\t5180\t-65\t[WPA2-PSK+SAE-CCMP][ESS]\tA\\\\\\\\B\n00:11:22:33:44:06\t5180\t-80\t[WPA2-EAP-CCMP][ESS]\tKantor\nrusak\n\n";; esac'
# tanpa-alamat: nobody gives an address, or with "dekat" in it only not where the channel was known.
# alamat-lambat: "<seconds until one is offered> <seconds until it is agreed on>". It asks -t times for an offer, and three times for that one, each time for -T seconds.
tool udhcpc 'echo alamat >> "$R/wifi-kerja"; t=3 T=3; while [ $# -gt 0 ]; do case $1 in -t) t=$2;; -T) T=$2;; esac; shift; done
if [ -f "$R/alamat-lambat" ]; then read -r offer agreed < "$R/alamat-lambat"; [ $((t * T)) -gt $offer ] && [ $((3 * T)) -gt $agreed ] || exit 1; fi
if [ -f "$R/tanpa-alamat" ]; then [ "$(cat "$R/tanpa-alamat")" = dekat ] && [ "$(di-udara dicari)" = semua ] || exit 1; fi; touch "$R/ip"'
# antena: the radio is switched on, whoever uses it. antena-lama: so many seconds until it is.
tool ifconfig 'if [ $# = 1 ]; then [ -f "$R/ip" ] && [ -f "$R/radio" ] && echo "          inet addr:10.0.0.7  Bcast:10.0.0.255"; elif [ "$2" = down ]; then rm -f "$R/ip" "$R/antena"; elif [ "$2" = up ]; then touch "$R/antena"; [ -f "$R/antena-lama" ] && /bin/sleep $(cat "$R/antena-lama"); fi; exit 0'
# Quick sleeps: the script waits whole seconds for real hardware. detik-utuh: it knows no parts of a second; usleep-saja: but usleep does.
tool sleep 'case $1 in *.*) [ -f "$R/detik-utuh" ] && { echo "sleep: invalid number" >&2; exit 1; }; /bin/sleep 0.01;; *) /bin/sleep 0.05;; esac'
tool usleep '[ -f "$R/usleep-saja" ] || exit 127; echo usleep >> "$R/wifi-kerja"; /bin/sleep 0.01'
[ -n "$simple" ] && echo "case \$1 in up) touch '$R/radio'; echo -n u >> '$R/ups'; /bin/sleep \$(cat '$R/lama' 2>/dev/null || echo 0.2); [ ! -f '$R/salah' ];; down) rm -f '$R/radio';; esac" > "$R/wifi.sh"
[ -n "$simple" ] || rm -rf /tmp/rimakata-wifi/pid /tmp/rimakata-wifi/radio /tmp/rimakata-wifi/ctrl # not the folder: the parts for the screens write to it at the same time
python3 -I "$(dirname "$0")/server.py" "$R/s.pem" "$R/s.key" "$R/port" & server=$!
for i in $(seq 100); do [ -s "$R/port" ] && break; /bin/sleep 0.05; done
PATH="$R/bin:$PATH" timeout ${BATAS:-100} $program "$R" "$(cat "$R/port")" "$R/ca.pem" $2; code=$?
[ $code = 124 ] && { echo "GAGAL: belum selesai setelah ${BATAS:-100} detik"; pkill -f "$R/bin/wpa_supplicant"; } # cut off in the middle, so of course it is still there
kill $server; pgrep -f "$R/bin/wpa_supplicant" >/dev/null && { echo "GAGAL: wpa_supplicant tertinggal"; pkill -f "$R/bin/wpa_supplicant"; code=1; }
rm -rf "$R"; exit $code
