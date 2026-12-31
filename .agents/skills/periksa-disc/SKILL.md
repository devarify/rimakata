---
name: periksa-disc
description: Use when something goes wrong with Rimakata on a real Snowsky Disc (musik berhenti, tidak ada suara, restart, macet, Bluetooth atau USB tidak bunyi, lirik tidak muncul, install failed), or when the card is connected to the computer and its jejak.txt or laporan.txt has to be read.
---

# Mencari kesalahan yang terjadi di Disc

Mulai dari jejaknya, bukan dari dugaan. Perangkat tiruan lebih ramah daripada yang asli, jadi "ujinya lulus" bukan jawaban.

## 1. Ambil jejaknya dulu

Pembukaan Rimakata berikutnya menulis `jejak.txt` dari awal, dan hanya satu kunjungan sebelumnya yang disimpan. Kalau kartunya masih di Disc, katakan sekarang juga: **jangan buka Rimakata dulu**, matikan Disc, lalu pasang kartunya ke komputer. Setelah itu **salin** (jangan pindahkan) dari `apps/rimakata/` ke folder di luar repositori:

| File | Isinya |
|---|---|
| `jejak.txt` | langkah kunjungan terakhir. Tanpa baris `closed` di akhirnya, kunjungan itu terputus |
| `jejak-lalu.txt` | kunjungan sebelumnya, bila ditutup dengan normal (sejak 1.12.0) |
| `jejak-restart.txt` | kunjungan terakhir yang terputus, kapan pun. Sampai 1.11.0 hanya yang terputus dalam menit pertamanya. File ini bisa peninggalan lama: cocokkan versi dan langkahnya |
| `jejak-menyala.txt` | Disc diminta mati, tetapi tetap menyala |
| `laporan.txt` | keadaan Disc saat lagu atau suara gagal |

Kartu pengguna hanya dibaca, dan isinya tidak keluar dari komputer ini: `laporan.txt` memuat nama file lagu, dan laporan lama juga alamat headphone.

Tanyakan sekaligus, dalam satu pesan: apa yang terlihat di layar, suaranya lewat mana (colokan, Bluetooth, USB), apakah hanya musiknya yang berhenti atau seluruh Disc, dan kira-kira jam berapa.

## 2. Cocokkan versinya

Baris `Rimakata x.y.z` di jejak harus versi yang sedang dicari. Kalau lebih lama, periksa dulu apakah sudah diperbaiki: [riwayat versi](../../../docs/catatan-pengembangan.md#2-riwayat-versi).

## 3. Baca dari baris terakhir ke atas

Arti tiap baris: [Membaca jejak.txt](../../../docs/catatan-pengembangan.md#membaca-jejaktxt-jejak-restarttxt-dan-jejak-menyalatxt). Isi laporan: [Membaca laporan.txt](../../../docs/catatan-pengembangan.md#5-membaca-laporantxt).

Bila beberapa baris cocok, yang lebih atas didahulukan. Angka memori diambil tepat sebelum langkah di barisnya, dan bila kartunya lambat, langkah yang paling akhir bisa tidak sempat tertulis.

| Yang tampak | Kemungkinan besar |
|---|---|
| memori di kolom kedua turun di bawah 20 MB | kehabisan memori |
| terputus sesudah `sound: opening the DAC`, memori lega | driver DAC |
| `crash: signal … at …` | kesalahan kode; barisnya: `bash tools/periksa.sh alamat <versi> <alamat>...` |
| sekitar 10 detik kosong, lalu terputus | watchdog: ada yang menahan sistem |
| `the sleep timer is over …: the Disc is switched off` | bukan kesalahan |
| `sound: ran dry for … ms` | prosesor atau kartu terlambat; lihat apa yang berjalan bersamaan |
| `no way for the sound` | sambungannya, bukan pemutarnya |

Kalau jejaknya tidak cukup untuk menunjuk sebab, tambahkan baris jejak (`guard_step`) di tempat yang gelap itu, dan katakan bahwa sebabnya belum diketahui. Jangan memperbaiki dugaan.

## 4. Jadikan uji

Tulis perilaku Disc itu sebagai `RULE(...)` di `tests/fake_hw.c` atau `tests/fake_decoder.c`, sampai pengujian gagal **dengan cara yang sama**. Baru kodenya diperbaiki, lewat [tambah-fitur](../tambah-fitur/SKILL.md).

## 5. Catat

Perilaku Disc yang baru diketahui masuk ke bab 3 [catatan pengembangan](../../../docs/catatan-pengembangan.md#3-yang-dipelajari-tentang-disc). Yang ternyata berjalan baik dipindahkan dari bab 6 ke "sudah terbukti".
