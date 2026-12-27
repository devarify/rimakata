<p align="center"><img src="assets/logo-terang.png" alt="Rimakata" width="360"></p>

# Rimakata

Pemutar musik dengan lirik berjalan untuk Snowsky Disc: album, artis, genre, playlist, lagu yang disukai, antrean, dan lirik yang mengikuti lagu. Setelan Wi-Fi, Bluetooth, dan equalizer diambil dari Disc, jadi tidak perlu diatur dua kali. Dipasang dari kartu TF; firmware tidak diubah.

> **Status 1.1.5:** memutar lagu, lirik lewat Wi-Fi, headphone Bluetooth, dan USB Audio ke AkLIAM PD6 sudah terbukti di Disc sungguhan pada versi sebelumnya. **Jangan memakai 1.1.0: pada percobaan pertama, Disc memulai ulang.** Yang baru di 1.1.5, yaitu penjaga telinga dan langkah volume USB, serta timer tidur dan status baterai dari 1.1.4, **baru lulus di simulator dan emulator**. Lihat [Yang perlu dipastikan di Disc](#yang-perlu-dipastikan-di-disc).

![Beranda, layar putar, dan lirik](docs/gambar/layar.png)

![Daftar album, isi album, dan playlist](docs/gambar/daftar.png)

![Tiga kartu Bagikan: lirik, info lagu, dan album](docs/gambar/bagikan.png)

![Warna menu, beranda berwarna Langit, dan timer tidur](docs/gambar/warna.png)

## Pasang
1. [Unduh rimakata.zip](https://github.com/devarify/rimakata/raw/main/dist/rimakata.zip), ekstrak, lalu salin folder `apps` ke bagian paling luar kartu TF. Jangan memakai tombol **Code → Download ZIP**; isinya kode sumber.
2. Di Disc, buka **File browser**, masuk ke `apps/rimakata`, ketuk `app.json`, lalu setujui pemasangan.
3. Kembali ke layar utama, geser ke **Rimakata**, lalu ketuk.

Langkah lengkap dengan gambar, cara memperbarui, menghapus, dan mengatasi masalah ada di **[panduan pasang](docs/panduan-pasang.md)**.

## Tombol dan sentuhan
| Tindakan | Hasil |
|---|---|
| Geser ke kanan mulai dari tepi kiri layar | Kembali, di semua layar kecuali papan ketik |
| Geser kiri / kanan dari tengah, di layar putar atau lirik | Lagu berikutnya / sebelumnya |
| Geser ke atas di layar putar | Buka lirik |
| Geser ke bawah di layar putar | Kembali ke daftar |
| Geser kanan di daftar | Kembali |
| Geser kiri di daftar | Buka layar putar |
| Ketuk `•••`, atau tahan sebuah lagu | Menu lagu: suka, tambah ke playlist, putar setelah ini, buka album atau artis, info lagu, bagikan. Dari layar putar ada juga timer tidur dan equalizer |
| Tekan tombol volume sekali, dua kali, atau tahan | Volume atau ganti lagu, sesuai pilihanmu di Settings milik Disc |
| Tombol putar | Putar atau jeda, juga saat layar mati |
| Tombol daya | Matikan atau nyalakan layar, musik tetap berjalan |
| Tahan tombol daya 3 detik | Keluar ke player bawaan |

## Yang diambil dari setelan Disc
| Setelan di Disc | Di Rimakata |
|---|---|
| Wi-Fi | Jaringan yang tersimpan di Disc langsung dipakai, tanpa mengetik sandi lagi |
| Bluetooth | Headphone yang sudah dipasangkan di Disc langsung muncul di **Pengaturan → Bluetooth** |
| Equalizer | Kurva EQ yang aktif diterapkan juga. Bisa diganti khusus di Rimakata lewat **••• → Equalizer**, tanpa mengubah Disc. Preset bertanda **Mirip** memakai kurva buatan Rimakata |
| Balance, filter DAC, DRE, volume maksimum | Diikuti |
| Fungsi tombol volume | Diikuti |
| Bahasa | Diikuti; bahasa yang belum ada memakai Inggris |
| Favorit dan playlist | Favorit masuk ke **Disukai**, playlist muncul bertanda **Disc** |

Rimakata hanya membaca setelan itu dan tidak pernah mengubahnya. Hasil bacaannya terlihat di **Pengaturan → Setelan dari Disc**. Ubah setelan di Settings milik Disc, lalu buka lagi Rimakata.

![Bluetooth, setelan dari Disc, dan pengatur waktu lirik](docs/gambar/disc.png)

### Mode Disc
| Mode Disc | Rimakata |
|---|---|
| **Pure Music** | Pakai mode ini |
| Storage | Tidak bisa dibuka, karena kartu sedang dipakai komputer |
| USB Audio | Suara dikirim ke DAC atau DAP di Type-C, lihat [USB Audio](#usb-audio). Sudah bersuara di AkLIAM PD6 |
| USB DAC, AirPlay, penerima Bluetooth | Fungsi itu milik player bawaan dan tidak ada di Rimakata. Kembalikan ke Pure Music dulu. Belum diuji |

### USB Audio
Disc bisa menjadi pengirim digital ke DAC atau DAP lain. Rimakata mengikuti mode yang dipilih di Disc:
1. Di Disc, pilih mode **USB Audio**. Di alat penerima, pilih mode USB DAC, lalu sambungkan kabelnya.
2. Putar satu lagu dari player bawaan sampai terdengar di alat penerima.
3. Tanpa mencabut kabel, buka Rimakata. Nama DAC muncul di **Pengaturan → USB Audio**.

Volume USB terpisah dan mulai dari 25. Tiap tekan tombol mengubahnya 3 dB. Untuk mengirim suara tanpa diubah, **kecilkan dulu volume DAC sampai hampir nol**, naikkan Rimakata ke 100, matikan equalizer, lalu atur kerasnya dari DAC. ReplayGain tetap diterapkan pada lagu yang punya tag-nya, dan terlihat di Info lagu. Batas volume maksimum di Disc tidak berlaku untuk USB. Kalau kabel dicabut, lagu dijeda. Selama di mode ini Disc tidak mengisi baterai dari Rimakata.

### Jaga telinga
Rimakata tidak bisa mengukur keras suara di telinga, karena volume DAC dan kepekaan headphone tidak terlihat dari Disc. Yang dijaga:
- **Volume USB:** di atas 40, Rimakata bertanya dulu apakah volume DAC sudah dikecilkan. Pertanyaan ini muncul lagi setiap kali DAC disambungkan, dan volume ditahan di 40 sampai dijawab.
- **Awal yang pelan:** saat DAC baru tersambung, suara naik bertahap dari senyap.
- **Istirahat:** setelah 60 menit mendengarkan muncul pengingat. Jeda 5 menit memulai hitungan dari awal. Kalau layar mati, pengingat muncul saat layar dinyalakan.

Pertanyaan volume dan pengingat bisa dimatikan di **Pengaturan → Jaga telinga**. Untuk colokan headphone dan Bluetooth, batas volume maksimum di Disc tetap berlaku.

## Lirik
Rimakata memakai lirik pertama yang tersedia, dengan urutan ini:
1. file yang kamu pilih sendiri
2. file `.lrc` di samping lagu dengan nama yang sama (`Lagu.flac` dan `Lagu.lrc`)
3. lirik di dalam file lagu
4. [LRCLIB](https://lrclib.net), lewat Wi-Fi Disc

Judul, artis, dan durasi (selisih paling banyak 2 detik) harus cocok. Kalau meragukan, lirik tidak ditampilkan, jadi lagu dengan tag yang rapi paling mudah ditemukan. Lirik yang diunduh disimpan sebagai `.lrc` di samping lagu, sehingga berikutnya tidak perlu Wi-Fi. File yang sudah ada tidak pernah ditimpa.

Lirik terlalu cepat atau lambat? Ketuk ikon pengatur di kiri bawah layar lirik, lalu − atau +. Hanya liriknya yang bergeser, musik tetap berjalan, dan pilihannya diingat untuk lagu itu. Mengetuk sebuah baris memindahkan lagu ke baris itu.

### Wi-Fi
Jaringan yang sudah tersimpan di Disc dipakai langsung. Jaringan lain bisa ditambahkan di Rimakata. Bila lebih mudah mengetik di PC, buat `apps/rimakata/wifi.txt`: baris pertama nama Wi-Fi, baris kedua sandinya. File itu dihapus setelah dibaca.

Wi-Fi hanya menyala saat mencari lirik. Yang dikirim ke LRCLIB hanya judul, artis, album, dan durasi lagu. Jaringan khusus WPA3 dan Wi-Fi kantor yang meminta nama pengguna belum didukung.

## Info lagu dan Bagikan
**••• → Info lagu** menampilkan yang biasa dicari audiophile: format dan resolusi (misalnya FLAC 24/96), bitrate, sample rate, bit depth, kanal, rasio kompresi, durasi, dan ukuran file. Untuk lagu yang sedang diputar ada juga sample rate yang dikirim ke DAC, dan apa saja yang diubah Rimakata pada suaranya (equalizer, ReplayGain, atau penggandaan sample rate). Angkanya dibaca dari file lagu.

**••• → Bagikan** membuka layar bersih untuk difoto. Kartu lagu yang sedang diputar ikut berganti saat lagu berikutnya mulai; jeda dulu kalau ingin memotretnya dengan tenang. Geser ke samping untuk berpindah di antara tiga kartu:
- **Album:** sampul besar, judul, artis, album, dan resolusi lagu.
- **Info lagu:** tabel bitrate, sample rate, bit depth, dan lainnya.
- **Lirik:** potongan lirik di atas warna sampul, hanya untuk lagu yang sedang diputar. Geser naik atau turun untuk memilih baris. Lirik yang belum ada dicari dulu lewat Wi-Fi.

Dibuka dari layar lirik, kartu lirik tampil lebih dulu, mulai dari baris yang sedang dinyanyikan.

Layar tetap terang selama 3 menit. Ketuk untuk kembali.

## Timer tidur, warna, dan baterai
- **Timer tidur:** **••• → Timer tidur** di layar putar. Pilih 15 sampai 90 menit, atau berhenti di akhir lagu. Selama terpasang, ikon bulan dan sisa menitnya tampil di puncak layar, dan cincin tipis di tepi layar menyusut. Suara mengecil dalam 12 detik terakhir, lalu lagu dijeda. Disc sendiri tetap menyala.
- **Warna menu:** **Pengaturan → Warna menu**, delapan pilihan. Layar putar dan lirik tetap mengikuti warna sampul.
- **Baterai:** persennya tampil di puncak beranda dan layar putar, dengan peringatan di 20% dan 10%.

## Yang perlu diketahui
- **Format:** FLAC, MP3, WAV, M4A, AAC, OGG, Opus, APE, WMA, AIFF. Lagu WMA tampil dengan nama file dan foldernya, karena tag WMA belum dibaca.
- **Belum ada:** DSD, streaming, dan putar tanpa jeda antar lagu. Pilihan gain tinggi atau rendah di Disc belum diikuti.
- **Playlist** disimpan sebagai file `.m3u8` di `apps/rimakata/playlist`. File `.m3u` dan `.m3u8` lain di kartu ikut tampil, tetapi tidak diubah.
- **ReplayGain** diterapkan bila tag-nya ada di lagu. Info lagu menunjukkannya.
- **Sampul:** JPEG sebesar apa pun bisa dipakai. PNG di atas kira-kira 1.500 × 1.500 piksel tidak dibuka, supaya memori Disc tidak habis; albumnya memakai gambar pengganti.
- **Mode aman:** kalau Rimakata terputus dalam menit pertamanya, pembukaan berikutnya tidak langsung memutar lagu dan tidak membaca sampul baru. Setelah satu menit berjalan baik, atau ditutup seperti biasa, semuanya kembali normal.
- **Bluetooth terputus:** lagu dijeda, tidak pindah ke suara keras.
- **Player bawaan berhenti** selama Rimakata terbuka dan kembali saat Rimakata ditutup. Ini aturan firmware: hanya satu yang bisa memakai layar dan suara. Untuk kembali, tahan tombol daya 3 detik atau pilih **Pengaturan → Keluar ke player Disc**.
- **Melanjutkan:** lagu, posisi, dan antrean terakhir diingat saat aplikasi dibuka lagi.
- **Mengisi baterai:** selama Rimakata terbuka, Rimakata yang mengatur pengisian, dengan perintah yang sama seperti firmware dan mengikuti batas 80% di Disc.
- **Hemat baterai:** layar redup lalu mati sendiri (15 dan 25 detik saat memutar; di layar lirik 20 detik dan 5 menit). Sekitar semenit setelah layar mati sendiri, layar sentuh ikut tidur; nyalakan dengan tombol daya.
- **Bahasa:** mengikuti sistem bila terbaca. Bisa diganti di Pengaturan: Indonesia, Inggris, Mandarin sederhana, Mandarin tradisional.

## Yang perlu dipastikan di Disc
Pada pemakaian pertama, mulai dengan volume rendah dan periksa:
- [x] aplikasi terpasang, terbuka, dan sentuhan bekerja
- [x] lagu terputar, Wi-Fi tersambung, dan lirik muncul (1.0.1)
- [x] terbuka tanpa memulai ulang Disc (1.1.1 sampai 1.1.3, 3 sampai 9 menit)
- [x] headphone Bluetooth tersambung dan bersuara (1.1.3)
- [x] DAC atau DAP di Type-C muncul dan bersuara di mode USB Audio (AkLIAM PD6)
- [ ] Pertanyaan volume muncul di atas 40, dan suara USB naik pelan saat DAC tersambung
- [ ] baterai terisi saat kabel daya dipasang dan Rimakata terbuka
- [ ] suara tetap ada setelah memajukan lagu dan setelah menggeser waktu lirik
- [ ] geser kiri dan kanan di layar lirik mengganti lagu
- [ ] geser ke kanan dari tepi kiri kembali, dan tidak tertukar dengan ganti lagu
- [ ] **Pengaturan → Setelan dari Disc** sama dengan isi Settings di Disc
- [ ] favorit dan playlist dari Disc muncul
- [ ] equalizer terdengar sama dengan di player bawaan
- [ ] Wi-Fi yang tersimpan di Disc langsung terpakai
- [ ] lirik tepat waktu lewat Bluetooth
- [ ] baterai lebih awet atau setidaknya setara dengan player bawaan
- [ ] player bawaan, Wi-Fi, dan Bluetooth kembali normal setelah Rimakata ditutup

Ada yang tidak sesuai? Lihat `apps/rimakata/laporan.txt` di kartu TF. Laporan itu tersimpan sendiri saat lagu atau suara gagal. Untuk masalah lain, buka **Pengaturan → Cek perangkat**, tekan dan tahan tiap tombol, lalu ketuk **Simpan laporan**. Isinya bisa memuat nama file lagu yang gagal, tetapi tidak nama Wi-Fi maupun sandi.

## Membangun sendiri
Di Linux atau WSL2 (Ubuntu, x86_64):

```sh
tools/siapkan.sh     # unduh SDK dan bahan lain ke ~/rimakata-dev
make -j8 package     # hasil di dist/apps/rimakata
make -j8 test        # semua pengujian di PC
bash tests/mips.sh ~/rimakata-dev/sdk dist/apps/rimakata/rimakata \
  ~/rimakata-dev/qemu/root/usr/bin/qemu-mipsel-static ~/rimakata-dev/build/mips
```

Perintah terakhir memeriksa biner dan menjalankan kode inti serta pemutar sebagai kode MIPS. Rancangannya ada di [docs/rancangan.md](docs/rancangan.md), dan perjalanan pengerjaannya di [docs/catatan-pengembangan.md](docs/catatan-pengembangan.md).

## Lisensi
Kode Rimakata berlisensi [MIT](LICENSE). Karya pihak lain yang dipakai tetap mengikuti lisensinya masing-masing, lihat [LISENSI.txt](LISENSI.txt). `libdisc_hw.so.1` disertakan sesuai petunjuk [SDK Snowsky Disc](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application) untuk aplikasi yang dibagikan; SDK itu sendiri belum mencantumkan lisensi. Rimakata bukan produk resmi FiiO.

Terima kasih kepada [Disc Albums](https://github.com/pipe-code/disc-albums) (MIT), yang catatannya menjelaskan cara decoder dan tombol Disc bekerja. Kodenya tidak dipakai di sini.
