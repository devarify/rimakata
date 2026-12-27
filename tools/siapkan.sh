#!/bin/bash
# Menyiapkan bahan untuk membangun Rimakata di Linux atau WSL2 (Ubuntu/Debian, x86_64).
# Pakai: tools/siapkan.sh [folder]      bawaan: ~/rimakata-dev; butuh sekitar 1 GB dan internet
# Perlu: git curl tar make gcc cmake python3 dpkg-deb file. Tidak memakai sudo dan tidak memasang apa pun ke sistem.
set -euo pipefail
D=${1:-$HOME/rimakata-dev}
SDK_COMMIT=6289c1dde513f51773eb4c9e9f6382515e772755
for c in git curl tar bzip2 make gcc cmake python3 dpkg-deb file sha256sum; do command -v $c > /dev/null || { echo "Belum ada: $c"; exit 1; }; done
mkdir -p "$D/hostlibs" "$D/qemu"; cd "$D"

fetch() { # fetch <url> <berkas> <sha256>
    [ -f "$2" ] && echo "$3  $2" | sha256sum -c --quiet 2> /dev/null && return
    curl -fsSL --retry 3 -o "$2.baru" "$1"
    echo "$3  $2.baru" | sha256sum -c --quiet || { echo "Isi $2 tidak sesuai, dibatalkan."; return 1; }
    mv "$2.baru" "$2"
}
sdk() {
    [ -d sdk/.git ] || git clone -q https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application.git sdk
    git -C sdk checkout -q $SDK_COMMIT
}
tls() {
    fetch https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.2/mbedtls-3.6.2.tar.bz2 mbedtls.tar.bz2 8b54fb9bcf4d5a7078028e0520acddefb7900b3e66fec7f7175bb5b7d85ccdca
    mkdir -p mbedtls; tar xjf mbedtls.tar.bz2 -C mbedtls --strip-components=1
}
isl() { # dipakai kompiler SDK, sudah tidak ada di distro baru
    fetch http://archive.debian.org/debian/pool/main/i/isl/libisl19_0.20-2_amd64.deb hostlibs/isl.deb d51e27d3fcba9bd0fe5f3303b61d08ebbd1a3bc57c40d467338b34f5d4ee762f
    dpkg-deb -x hostlibs/isl.deb hostlibs/root
}
qemu() { # hanya untuk tests/mips.sh
    fetch http://archive.ubuntu.com/ubuntu/pool/universe/q/qemu/qemu-user-static_6.2+dfsg-2ubuntu6.32_amd64.deb qemu/q.deb 7a714bfa6e67ace04af7110ac28469639cb4194e4d4863f4b23784bd57a13ae5
    dpkg-deb -x qemu/q.deb qemu/root
}
sdk & a=$!; tls & b=$!; isl & c=$!; qemu & q=$!
ok=1; wait $a || ok=0; wait $b || ok=0; wait $c || ok=0
wait $q || echo "Emulator MIPS tidak terunduh; hanya tests/mips.sh yang membutuhkannya."
[ $ok = 1 ] || { echo "Belum lengkap. Periksa internet lalu jalankan lagi."; exit 1; }
echo "Siap di $D. Lanjut: make package DEPS=$D"
