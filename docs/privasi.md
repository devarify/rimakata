# Privasi dan keamanan

Halaman ini menjelaskan apa saja yang dibaca, disimpan, dan dikirim Rimakata, serta cara memeriksanya sendiri.

## Ringkasnya
- Tidak ada akun, iklan, atau pelacakan.
- Yang dihubungi hanya [LRCLIB](https://lrclib.net), untuk mencari lirik. Ini bisa dimatikan. Server kedua, [LRCMux](https://lrcmux.dev), baru dihubungi kalau kamu menyalakan **Sumber cadangan**.
- Sandi Wi-Fi tidak pernah dikirim dan tidak pernah ditulis ke laporan.
- Setelan dan basis data Disc hanya dibaca. Firmware tidak diubah.

## Yang dikirim lewat internet
| Dikirim | Kapan |
|---|---|
| Judul, artis, album, dan durasi lagu yang diputar serta sampai 5 lagu berikutnya di antrean | Saat layar lirik atau kartu lirik dibuka dan lirik sinkron lagu itu belum ada di kartu |
| Nama dan versi aplikasi (`Rimakata/1.4.1`) | Bersama permintaan di atas |

Seperti semua server, keduanya juga melihat alamat internetmu. Permintaannya lewat HTTPS dan sertifikat servernya diperiksa. Kalau server meminta waktu istirahat, Rimakata menurutinya. Tidak ada laporan atau statistik yang dikirim; `laporan.txt` dan `jejak.txt` hanya ada di kartumu sampai kamu sendiri membagikannya.

**Menolaknya:** ketuk **Pengaturan → Lirik & internet → Lirik online** sampai tertulis **Tidak**. Pencarian yang sedang berjalan langsung berhenti. Setelah itu, Rimakata hanya memakai lirik di kartu dan di dalam file lagu. Wi-Fi baru menyala kalau kamu sendiri membuka **Pengaturan → Wi-Fi**.

### Sumber cadangan
Mati sejak awal. Setelah dinyalakan di **Pengaturan → Lirik & internet**, hanya lagu yang lirik sinkronnya tidak didapat dari LRCLIB yang ditanyakan ke LRCMux, dengan data yang sama seperti di tabel di atas. "Tidak didapat" berarti LRCLIB tidak punya, atau sedang tidak bisa menjawab. LRCMux lalu mencarinya di layanan lain: Deezer, KuGou, YouTube Music, Genius, dan NetEase. Yang menghubungi layanan-layanan itu LRCMux, bukan Disc, jadi mereka tidak melihat alamat internetmu.

Yang perlu kamu tahu sebelum menyalakannya, menurut keadaan pada 28 Desember 2026:
- [Kodenya terbuka](https://github.com/f1nniboy/lrcmux), tetapi situsnya tidak menyebutkan siapa yang mengelola server umumnya dan tidak memuat pernyataan privasi.
- Menurut kodenya, server itu bisa mencatat alamat internetmu bersama lagu yang ditanyakan. Apakah itu dilakukan, dan berapa lama disimpan, tidak disebutkan.
- Layanan-layanan itu ditanyai lewat jalur yang tidak didokumentasikan pemiliknya, jadi sumber ini bisa berhenti bekerja sewaktu-waktu.

Mengetuknya sekali lagi langsung mematikannya. Pencarian yang sedang berjalan ikut dihentikan, juga untuk lagu-lagu berikutnya. Lirik yang sudah tersimpan di kartu tetap ada.

## Yang dibaca dari Disc
| Data | Untuk apa |
|---|---|
| `/usr/data/wpa_supplicant.conf`, berisi nama dan sandi Wi-Fi yang tersimpan di Disc | Menyambung tanpa mengetik sandi lagi |
| `/usr/data/fiio/db/sysconfig.db` | Bahasa, mode, equalizer, balance, batas volume, fungsi tombol |
| `/usr/data/fiio/db/song.db` | Favorit, playlist, dan kurva equalizer |
| `/usr/data/fiio/db/theme.db` | Susunan layar kunci bawaan, tanpa gambarnya. Hanya untuk `laporan.txt` |
| Lagu, sampul, lirik, dan playlist di kartu TF | Memutar dan menampilkannya |

File Wi-Fi itu memang berisi sandi, jadi begini perlakuannya:
- Program Wi-Fi milik sistem butuh satu file berisi semua jaringan. Rimakata menyusunnya di `/tmp`, yang ada di RAM, dengan izin baca hanya untuk pemiliknya, lalu menghapusnya begitu perintahnya selesai.
- Sampai versi 1.2.1, file sementara itu dibuat di memori tetap Disc sebelum dihapus. Versi 1.3.0 tidak lagi melakukannya, dan membersihkan sisanya kalau ada.
- Tidak mau file itu dibaca sama sekali? Pilih **Tidak** di **Pengaturan → Lirik & internet → Pakai Wi-Fi Disc**, lalu tambahkan jaringannya sendiri di Rimakata.

## Yang disimpan
| Tempat | Isi |
|---|---|
| `/usr/data/rimakata` di memori Disc | Lagu dan posisi terakhir, pilihan di Pengaturan, kapasitas baterai yang terukur, alamat headphone Bluetooth terakhir, daftar koleksi, geseran waktu lirik, lirik unduhan tanpa waktu, dan jaringan Wi-Fi yang ditambahkan di Rimakata |
| `apps/rimakata` di kartu TF | Playlist, sampul yang diperkecil, `laporan.txt`, dan `jejak.txt` |
| Di samping lagu | Lirik unduhan yang sinkron (`.lrc`) |

- Sandi Wi-Fi yang diketik di Rimakata disimpan sebagai kunci WPA, bukan teks aslinya. Kunci itu tetap cukup untuk masuk ke jaringan tersebut, jadi perlakukan seperti sandi.
- `wifi.txt` dihapus dari kartu setiap kali Rimakata dibuka, baik isinya bisa dipakai maupun tidak.
- `laporan.txt` memuat nama file lagu yang terakhir diputar, setelan Disc berupa angka, dan daftar program yang berjalan. Nama Wi-Fi dan sandi tidak ditulis, dan alamat perangkat Bluetooth disamarkan. Laporan dari versi 1.1.3 dan sebelumnya masih memuat alamat headphone, jadi jangan dibagikan.

## Yang diubah di Disc
Rimakata tidak menulis ke setelan atau basis data player bawaan. Dua hal bisa ikut berubah karena memakai program sistem:
- headphone yang dipasangkan lewat Rimakata bisa ikut dikenal Disc
- volume Bluetooth milik sistem dinaikkan selama headphone dipakai, lalu dikembalikan

## Memeriksa sendiri
Kodenya ada di repositori ini. Tempat yang paling berguna untuk dibaca:

| Yang ingin diperiksa | File |
|---|---|
| Alamat yang dihubungi | [`src/main.c`](../src/main.c) |
| Yang dikirim, dan pemeriksaan sertifikat | [`src/lyrics.c`](../src/lyrics.c), [`src/http.c`](../src/http.c) |
| Perlakuan terhadap sandi Wi-Fi | [`src/wifi.c`](../src/wifi.c), [`src/wifi.sh`](../src/wifi.sh) |
| Isi laporan | [`src/report.c`](../src/report.c) |
| Pembacaan basis data Disc | [`src/stock.c`](../src/stock.c) |

**File yang diunduh tidak berubah di jalan?** Bandingkan sidik jarinya dengan [`dist/SHA256SUMS`](../dist/SHA256SUMS):

```sh
sha256sum rimakata.zip                        # Linux atau macOS dengan coreutils
certutil -hashfile rimakata.zip SHA256        # Windows
```

**Programnya benar dibuat dari kode ini?** Sejak 1.3.0 tidak ada jam pembuatan di dalamnya, jadi kode yang sama menghasilkan program yang sama. Di Linux atau WSL2:

```sh
tools/siapkan.sh && make -j8 package
cd dist && sha256sum -c SHA256SUMS && git diff --stat   # tidak boleh ada yang berubah
```

`libdisc_hw.so.1` berasal dari SDK FiiO dan hanya tersedia sebagai biner, jadi isinya tidak bisa diperiksa dari kode ini.

## Melaporkan celah keamanan
Buka [issue di GitHub](https://github.com/devarify/rimakata/issues). Jangan menempelkan sandi atau isi `wpa_supplicant.conf`.
