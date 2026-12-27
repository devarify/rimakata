<p align="center"><img src="assets/logo-terang.png" alt="Rimakata" width="360"></p>

# Rimakata

Pemutar musik dengan lirik berjalan untuk Snowsky Disc. Pilih album, putar, dan liriknya mengikuti lagu. Dipasang dari kartu TF; firmware tidak diubah.

> **Status:** sudah diuji di simulator dan emulator, **belum dicoba di Disc sungguhan**. Lihat [Yang perlu dipastikan di Disc](#yang-perlu-dipastikan-di-disc).

![Layar koleksi, putar, dan lirik](docs/gambar/layar.png)

## Pasang
1. [Unduh ZIP](https://github.com/devarify/rimakata/archive/refs/heads/main.zip), ekstrak, lalu salin folder `dist/apps` ke bagian paling luar kartu TF.
2. Di Disc, buka **File browser**, masuk ke `apps/rimakata`, ketuk `app.json`, lalu setujui pemasangan.
3. Kembali ke layar utama, geser ke **Rimakata**, lalu ketuk.

Langkah lengkap dengan gambar, cara memperbarui, menghapus, dan mengatasi masalah ada di **[panduan pasang](docs/panduan-pasang.md)**.

## Tombol dan sentuhan
| Tindakan | Hasil |
|---|---|
| Tekan Vol+ / Vol− | Volume |
| **Tahan Vol+** / **tahan Vol−** | Lagu sebelumnya / berikutnya, juga saat layar mati |
| Tombol putar | Putar atau jeda |
| Tombol daya | Matikan atau nyalakan layar, musik tetap berjalan |
| Tahan tombol daya 3 detik | Keluar ke tampilan bawaan Disc |
| Geser kiri / kanan | Lagu berikutnya / sebelumnya |
| Geser ke atas / ke bawah | Buka lirik / kembali |
| Tarik garis di tepi layar | Pindah ke bagian lain dari lagu |

## Lirik
Rimakata memakai lirik pertama yang tersedia, dengan urutan ini:
1. file yang kamu pilih sendiri
2. file `.lrc` di samping lagu dengan nama yang sama (`Lagu.flac` dan `Lagu.lrc`)
3. lirik di dalam file lagu
4. [LRCLIB](https://lrclib.net), lewat Wi-Fi Disc

Judul, artis, dan durasi (selisih paling banyak 2 detik) harus cocok. Kalau meragukan, lirik tidak ditampilkan, jadi lagu dengan tag yang rapi paling mudah ditemukan. Lirik yang diunduh disimpan sebagai `.lrc` di samping lagu, sehingga berikutnya tidak perlu Wi-Fi. File yang sudah ada tidak pernah ditimpa.

Lirik terlalu cepat atau lambat? Pakai **Geser waktu** di layar lirik. Pilihannya diingat untuk lagu itu.

### Wi-Fi
Pilih jaringan dan ketik sandinya di Disc. Bila lebih mudah mengetik di PC, buat `apps/rimakata/wifi.txt`: baris pertama nama Wi-Fi, baris kedua sandinya. File itu dihapus setelah dibaca.

Wi-Fi hanya menyala saat mencari lirik. Yang dikirim ke LRCLIB hanya judul, artis, album, dan durasi lagu. Jaringan khusus WPA3 dan Wi-Fi kantor yang meminta nama pengguna belum didukung.

## Yang perlu diketahui
- **Format:** FLAC, MP3, WAV, M4A, AAC, OGG, Opus, APE, WMA, AIFF.
- **Belum ada:** DSD, Bluetooth, streaming, equalizer.
- **Player bawaan berhenti** selama Rimakata terbuka dan kembali saat Rimakata ditutup. Keduanya tidak berjalan bersamaan.
- **Melanjutkan:** lagu dan posisi terakhir diingat saat aplikasi dibuka lagi.
- **Baterai:** layar redup lalu mati sendiri (15 dan 25 detik saat memutar; di layar lirik 20 detik dan 5 menit). Sekitar semenit setelah layar mati sendiri, layar sentuh ikut tidur; nyalakan dengan tombol daya.
- **Bahasa:** mengikuti sistem bila terbaca. Bisa diganti di Pengaturan: Indonesia, Inggris, Mandarin sederhana, Mandarin tradisional.

## Yang perlu dipastikan di Disc
Pada pemakaian pertama, mulai dengan volume rendah dan periksa:
- [ ] aplikasi terbuka, sentuhan tepat, dan suara keluar
- [ ] lagu 44,1 kHz dan 48 kHz terdengar pada kecepatan normal
- [ ] waktu lagu benar, dan menarik garis tepi memindahkan lagu ke tempat yang tepat
- [ ] tahan Vol+ dan Vol− mengganti lagu
- [ ] Wi-Fi tersambung dan lirik muncul
- [ ] bahasa mengikuti pengaturan Disc
- [ ] baterai lebih awet atau setidaknya setara dengan player bawaan
- [ ] player bawaan kembali normal setelah Rimakata ditutup

Ada yang tidak sesuai? Buka **Pengaturan → Cek perangkat**, tekan dan tahan tiap tombol, lalu ketuk **Simpan laporan**. Hasilnya `apps/rimakata/laporan.txt` di kartu TF, tanpa nama Wi-Fi maupun sandi.

## Membangun sendiri
Di Linux atau WSL2 (Ubuntu, x86_64):

```sh
tools/siapkan.sh     # unduh SDK dan bahan lain ke ~/rimakata-dev
make -j8 package     # hasil di dist/apps/rimakata
make -j8 test        # semua pengujian di PC
bash tests/mips.sh ~/rimakata-dev/sdk dist/apps/rimakata/rimakata \
  ~/rimakata-dev/qemu/root/usr/bin/qemu-mipsel-static ~/rimakata-dev/build/mips
```

Perintah terakhir memeriksa biner dan menjalankan kode inti serta pemutar sebagai kode MIPS. Rancangannya ada di [docs/rancangan.md](docs/rancangan.md).

## Lisensi
Kode Rimakata berlisensi [MIT](LICENSE). Karya pihak lain yang dipakai tetap mengikuti lisensinya masing-masing, lihat [LISENSI.txt](LISENSI.txt). `libdisc_hw.so.1` disertakan sesuai petunjuk [SDK Snowsky Disc](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application) untuk aplikasi yang dibagikan; SDK itu sendiri belum mencantumkan lisensi. Rimakata bukan produk resmi FiiO.
