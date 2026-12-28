# Privasi dan keamanan

Halaman ini menjelaskan apa saja yang dibaca, disimpan, dan dikirim Rimakata, serta cara memeriksanya sendiri.

## Ringkasnya
- Tidak ada akun, iklan, atau pelacakan.
- Satu-satunya server yang dihubungi adalah [LRCLIB](https://lrclib.net), untuk mencari lirik. Ini bisa dimatikan.
- Sandi Wi-Fi tidak pernah dikirim dan tidak pernah ditulis ke laporan.
- Setelan dan basis data Disc hanya dibaca. Firmware tidak diubah.

## Yang dikirim lewat internet
| Dikirim | Kapan |
|---|---|
| Judul, artis, album, dan durasi lagu yang diputar serta sampai 5 lagu berikutnya di antrean | Saat layar lirik atau kartu lirik dibuka dan lirik lagu itu belum ada di kartu |
| Nama dan versi aplikasi (`Rimakata/1.3.0`) | Bersama permintaan di atas |

Seperti semua server, LRCLIB juga melihat alamat internetmu. Permintaannya lewat HTTPS dan sertifikat servernya diperiksa. Tidak ada laporan atau statistik yang dikirim; `laporan.txt` dan `jejak.txt` hanya ada di kartumu sampai kamu sendiri membagikannya.

**Mematikannya:** **Pengaturan → Privasi → Lirik online**. Setelah dimatikan, Rimakata hanya memakai lirik di kartu dan di dalam file lagu. Wi-Fi baru menyala kalau kamu sendiri membuka **Pengaturan → Wi-Fi**.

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
- Tidak mau file itu dibaca sama sekali? Matikan **Pengaturan → Privasi → Wi-Fi dari Disc**, lalu tambahkan jaringannya sendiri di Rimakata.

## Yang disimpan
| Tempat | Isi |
|---|---|
| `/usr/data/rimakata` di memori Disc | Lagu dan posisi terakhir, pilihan di Pengaturan, alamat headphone Bluetooth terakhir, daftar koleksi, geseran waktu lirik, dan jaringan Wi-Fi yang ditambahkan di Rimakata |
| `apps/rimakata` di kartu TF | Playlist, sampul yang diperkecil, `laporan.txt`, dan `jejak.txt` |
| Di samping lagu | Lirik unduhan (`.lrc`) |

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
| Alamat yang dihubungi dan pemeriksaan sertifikat | [`src/http.c`](../src/http.c), [`src/lyrics.c`](../src/lyrics.c) |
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
