---
name: tambah-fitur
description: Use when adding, changing or removing anything in the Rimakata app, or fixing a bug in it (fitur baru, ubah halaman, setelan baru, perbaiki kesalahan), before touching src/ or tests/.
---

# Menambah atau mengubah fitur

Yang sudah berjalan lebih berharga daripada yang baru. Fitur selesai bila ujinya sendiri lulus **dan** uji tetangganya tetap lulus.

Sebelum mulai, baca [batas di AGENTS.md](../../../AGENTS.md#batas-yang-tidak-boleh-dilanggar). Untuk halaman atau tulisan di layar, baca juga [DESIGN.md](../../../DESIGN.md).

## 1. Cari tempatnya

1. Cari fitur terdekat di [docs/fitur.md](../../../docs/fitur.md): filenya, bagian ujinya, dan tabel **Yang menyentuh banyak fitur**. Catat daftar bagian ujinya; itu dipakai di langkah 4.
2. Baca janji fitur itu di [Aturan perilaku](../../../docs/rancangan.md#aturan-perilaku). Bila permintaannya bertentangan dengan janji di sana, katakan dulu kepada pemilik proyek.
3. Periksa apakah hal yang sama sudah ada dengan nama lain.

## 2. Tulis ujinya

| Yang diubah | Tempat ujinya |
|---|---|
| Halaman, tombol, tulisan, simpanan yang terlihat | `part_…` di `tests/sim.c` |
| Hitungan, isi file simpanan, koleksi, tag, lirik | `tests/test_core.c` |
| Suara | `tests/test_player.c` |
| Internet | `tests/test_net.c`; pembaruan: `tests/test_update.c` |
| Membuka, menutup, mematikan Disc | `tests/test_main.c` |
| Kesalahan yang ditemukan di Disc | mula-mula `RULE(...)` di `tests/fake_*.c`, sampai gagalnya sama |

Perluas bagian yang ada. Bagian baru dibuat bila yang lama sudah lebih dari 40 detik (batasnya 100): fungsinya di `sim.c`, namanya di `main` file itu dan di `tests/run.sh`, lalu di `docs/fitur.md`.

Uji layar bekerja seperti jari dan mata pengguna:

```c
language("id"); open_app(); ready();                   /* "ready": beranda tampil, kartu selesai dibaca */
to_song("Kota Selepas Hujan", "Lampu Jalan");          /* album, lalu judul; lagunya mulai */
tap_icon(IC_MORE_HORIZ); run(80); tap_text("Timer tidur"); run(100);
CHECK(sees("15 mnt")); shot("65-timer"); whole("timer"); /* terlihat, dipotret, utuh */
later(900);                                             /* 15 menit berlalu; jam dinding tidak ikut */
CHECK(holds("data/terakhir", "volume-dac=40"));        /* yang tertulis di simpanan */
close_app(); open_app(); ready();                      /* masih ada sesudah dibuka lagi? */
```

Uji selalu: keadaan awal, sesudah diganti, sesudah ditutup dan dibuka lagi, simpanan lama yang belum punya barisnya, isi simpanan yang ngawur, ketukan ganda, layar mati di tengahnya, dan keempat bahasa.

Perubahan yang datang dari utas lain ditunggu **sampai datang** (`SOON(…)` di `test_player.c`, `WAIT(…)` di `test_remote.c`), bukan sekian milidetik. Jeda yang tetap hanya untuk memastikan sesuatu *tidak* terjadi. Kalau tidak, ujinya gagal begitu komputernya sibuk, dan seluruh putarannya terbuang. Uji yang dibuat lebih sabar dicoba lagi dengan kode yang sengaja dirusak: yang terlalu sabar selalu lulus.

Jalankan dan **lihat ujinya gagal** karena fiturnya belum ada.

## 3. Tulis kodenya

- Tulisan baru: satu nama di `src/text.h`, empat bahasa di `src/text.c`.
- Setelan baru punya kolom di `saved_state` (`src/store.h`), tiga tempat di `src/store.c` (nilai awal di `store_load`, dibaca dengan batas yang masuk akal, ditulis di `store_save`), dan tiga di `src/ui.c` (variabelnya, dimuat di `ui_start`, disimpan di `save`). Contoh yang lengkap: `carry_on`. Baris baru saja; yang lama tidak diubah.
- Yang bisa lama (kartu, Wi-Fi, Bluetooth, program lain) tidak pernah di utas layar.
- File `src/*.c` baru: tambahkan ke `NAMES` di Makefile, ke daftar di `tests/mips.sh` bila dipakai inti atau pemutar, dan ke `docs/fitur.md`.

## 4. Pastikan yang lama masih utuh

```sh
bash tools/periksa.sh cepat <bagian fiturnya> <bagian tetangganya>
bash tools/periksa.sh gambar build/periksa/lihat.png <nama gambar>...   # lalu buka dan lihat
bash tools/periksa.sh semua                                             # sekitar 3 menit, di latar belakang
bash tools/periksa.sh bangun                                            # kompiler Disc lebih ketat; dist/ tidak disentuh
```

Dua perintah pertama cukup selama kodenya masih berubah, dan selesai dalam semenit. `semua` dijalankan sekali, setelah tidak ada lagi yang akan diubah. Bila versinya langsung diterbitkan, `semua` sudah termasuk di `periksa.sh rilis`.

Halaman baru juga ditambahkan ke `part_besar` di `tests/sim.c` (atau `part_menu`, bila dibuka dari menu lagu yang sedang diputar), supaya diperiksa dalam empat bahasa dengan huruf besar.

Tambahkan `periksa.sh ras <bagian>` bila ada utas atau data bersama yang baru, dan `periksa.sh silang` bila isi simpanan atau `koleksi` berubah.

Bagian yang gagal sekali lalu lulus belum selesai. Catatannya disimpan di `build/periksa/gagal`; baca itu, lalu pancing lagi dengan `bash tools/periksa.sh berulang 5 <bagian>`.

Uji lama yang gagal berarti janji lama dilanggar. Perbaiki kodenya. Ujinya hanya diubah bila pemilik proyek memang meminta perilaku yang berbeda, dan itu disebut di laporan.

## 5. Dokumennya

| File | Yang ditulis |
|---|---|
| `docs/fitur.md` | fitur dan bagian ujinya |
| `docs/rancangan.md` | layarnya, dan janjinya di Aturan perilaku |
| `docs/panduan-pasang.md` | cara memakainya, untuk pengguna |
| `README.md` | ringkasan fiturnya, dan yang perlu dicoba di Disc |
| `docs/privasi.md` | bila ada yang baru dibaca, disimpan, atau dikirim |
| `docs/catatan-pengembangan.md` | keputusan dan alasannya; yang belum terbukti di Disc masuk bab 6 |

## 6. Berhenti di sini

Laporkan apa yang berubah, uji mana yang lulus, dan apa yang belum pernah dicoba di Disc. Commit, push, dan nomor versi menunggu permintaan; langkahnya di [rilis](../rilis/SKILL.md).
