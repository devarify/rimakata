# Cara memasang Rimakata di Snowsky Disc

Rimakata adalah pemutar musik dengan lirik berjalan. Aplikasinya disimpan di kartu TF dan firmware Disc tidak diubah.

![Beranda, layar putar, dan lirik](gambar/layar.png)

> **Versi 1.1.5.** Jangan memakai 1.1.0, karena Disc bisa memulai ulang. Memutar lagu, lirik lewat Wi-Fi, headphone Bluetooth, dan USB Audio sudah berjalan di Disc sungguhan. Penjaga telinga, timer tidur, dan status baterai baru lulus di simulator. Cadangkan isi kartu TF dulu, dan mulai mendengarkan dengan volume rendah. Aplikasi pihak ketiga di Disc berjalan dengan akses penuh ke sistem, jadi pasang hanya dari sumber yang kamu percaya.

## Siapkan
- Snowsky Disc dengan firmware terbaru. Pastikan ada menu **Settings → App management**. Kalau belum ada, [perbarui firmware](https://www.fiio.com/newsinfo/1111807.html) dulu. Aplikasi sejenis, Disc Albums, meminta V2.73 ke atas.
- Kartu TF berformat FAT32 atau exFAT, berisi lagumu.
- Komputer dan pembaca kartu.

## 1. Salin ke kartu TF
1. Unduh **[rimakata.zip](https://github.com/devarify/rimakata/raw/main/dist/rimakata.zip)**. Jangan memakai tombol **Code → Download ZIP** di GitHub, karena isinya kode sumber.
2. Ekstrak di komputer, lalu buka foldernya sampai terlihat folder `apps`.
3. Salin folder `apps` itu ke bagian paling luar kartu TF. Kalau kartu sudah punya folder `apps`, gabungkan saja.
4. Keluarkan kartu dengan aman (*eject*) dari komputer.

Susunannya harus seperti ini:

```text
Kartu TF
├── apps
│   └── rimakata
│       ├── app.json
│       ├── bt.sh
│       ├── icon.png
│       ├── libdisc_hw.so.1
│       ├── LISENSI.txt
│       ├── rimakata
│       └── wifi.sh
└── (lagu-lagumu)
```

## 2. Pasang di Disc
1. Masukkan kartu TF, lalu nyalakan Disc. Kalau kartunya diisi lewat kabel USB, keluar dulu dari mode Storage.
2. Di layar utama, buka **File browser**.
3. Masuk ke `apps`, lalu `rimakata`.
4. Ketuk `app.json`, lalu setujui pemasangan.
5. Kembali ke layar utama, geser sampai terlihat **Rimakata**, lalu ketuk.

Pemasangan cukup sekali. Kartu TF harus tetap terpasang karena aplikasinya ada di sana. Saat pertama dibuka, Rimakata membaca semua lagu di kartu, jadi tunggu sampai koleksinya muncul.

## 3. Wi-Fi untuk lirik
Jaringan yang sudah tersimpan di Settings milik Disc langsung dipakai, jadi biasanya tidak ada yang perlu diatur. Untuk jaringan lain:
1. Putar lagu, lalu geser ke atas untuk membuka lirik.
2. Ketuk **Sambungkan Wi-Fi**, pilih jaringan, ketik sandinya, lalu ketuk **Sambung**.

![Tidak ada Wi-Fi, pilih Wi-Fi, dan ketik sandi](gambar/wifi.png)

Lirik dicari di LRCLIB dan disimpan di kartu, jadi lagu yang sama tidak perlu Wi-Fi lagi.

**Malas mengetik di layar kecil?** Di komputer, buat file `wifi.txt` di folder `apps/rimakata`. Baris pertama nama Wi-Fi, baris kedua sandinya. Rimakata membacanya saat dibuka, lalu menghapusnya.

**Tidak ada Wi-Fi?** Salin file `.lrc` ke samping lagu dengan nama yang sama, misalnya `Lagu.flac` dan `Lagu.lrc`.

## 4. Headphone Bluetooth
1. Pasangkan headphone di Settings milik Disc seperti biasa. Headphone baru juga bisa dicari dari Rimakata.
2. Di Rimakata, ketuk ikon roda gigi di beranda, lalu **Bluetooth**.
3. Ketuk **Bluetooth** untuk menyalakan. Ini butuh beberapa detik.
4. Ketuk nama headphone dan tunggu sampai tertulis **Tersambung**.

Headphone terakhir disambungkan lagi sendiri saat Rimakata dibuka berikutnya. Kalau sambungannya putus, lagu dijeda.

![Bluetooth, setelan dari Disc, dan pengatur waktu lirik](gambar/disc.png)

## Setelan yang mengikuti Disc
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

## Mode Disc
Disc punya beberapa mode kerja di **Settings → Working Mode**.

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

## Tombol yang perlu diingat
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

Kamu juga bisa keluar lewat **Pengaturan → Keluar ke player Disc**.

**Player bawaan berhenti selama Rimakata terbuka.** Firmware Disc hanya mengizinkan satu aplikasi memakai layar dan suara. Keluar dari Rimakata untuk kembali ke player bawaan.

## Memperbarui
1. Salin folder `apps/rimakata` yang baru ke kartu, timpa yang lama.
2. Di Disc, ketuk lagi `app.json` dan setujui. **Jangan lewatkan langkah ini kalau datang dari versi sebelum 1.1.4:** tanpa itu, USB Audio tidak akan jalan.

Lirik, playlist, dan pengaturanmu tetap ada. Setelah pembaruan, koleksi bisa dibaca ulang sekali, jadi pembukaan pertama lebih lama.

## Menghapus
1. Di Disc, buka **Settings → App management**, ketuk **Rimakata**, lalu setujui.
2. Di komputer, hapus folder `apps/rimakata` dari kartu TF.

## Kalau ada masalah
| Masalah | Yang bisa dicoba |
|---|---|
| "Install failed, check app.json and the executable" | Yang diketuk harus `apps/rimakata/app.json` di bagian paling luar kartu, dan file `rimakata` harus ada di folder yang sama. Hapus folder `rimakata-main` kalau ada di kartu, lalu ulangi langkah 1. |
| Ketuk `app.json` tidak terjadi apa-apa | Perbarui firmware. Pastikan semua file ada di `apps/rimakata`, bukan di `apps/rimakata/rimakata` atau langsung di `apps`. |
| Rimakata tidak ada di layar utama | Ulangi langkah 2 dan pastikan pemasangan disetujui. |
| Rimakata tidak mau terbuka | Pastikan kartu TF terpasang. Salin ulang foldernya, lalu pasang lagi. |
| Disc memulai ulang saat Rimakata dibuka | Pastikan versinya 1.1.1 atau lebih baru. Buka sekali lagi: Rimakata akan memakai **mode aman**. Lalu kirim `jejak.txt` dan `jejak-restart.txt` dari `apps/rimakata` seperti di bawah. Kalau tetap terjadi, hapus Rimakata dari Disc. |
| Tertulis "Dibuka dengan mode aman" | Pembukaan sebelumnya terputus. Setelah semenit berjalan baik atau ditutup seperti biasa, pembukaan berikutnya normal lagi. |
| "Belum ada lagu" | Simpan lagu di luar folder `apps`. Format yang didukung: FLAC, MP3, WAV, M4A, AAC, OGG, Opus, APE, WMA, AIFF. |
| "Lagu ini tidak bisa diputar" | Kalau terjadi pada banyak lagu, pastikan versinya 1.0.1 atau lebih baru (**Pengaturan → Cek perangkat**). Kalau masih terjadi, kirim laporannya seperti di bawah. |
| Ikon di layar utama terpotong atau masih yang lama | Perbarui ke versi terbaru, lalu ketuk lagi `app.json` dan setujui. |
| "Wi-Fi gagal tersambung" | Periksa sandi dan dekati router. Jaringan khusus WPA3 dan Wi-Fi kantor yang meminta nama pengguna belum didukung. |
| "Lirik tidak ditemukan" | Periksa judul, artis, dan album di tag lagu. Kalau memang belum ada di LRCLIB, pakai file `.lrc`. |
| Lirik terlalu cepat atau lambat | Ketuk ikon pengatur di kiri bawah layar lirik, lalu − atau +. |
| Suara hilang setelah menggeser waktu lirik atau memajukan lagu | Kemungkinan besar kesalahan versi 1.0.1. Perbarui ke versi terbaru; kalau masih terjadi, kirim laporannya. |
| "Suara belum siap" | Pastikan Disc di mode Pure Music, lalu ketuk **Coba lagi**. |
| Tertulis "Pasang ulang untuk USB" | Disc masih memakai pendaftaran lama. Keluar, ketuk `app.json` sekali lagi di File browser, lalu setujui. |
| "DAC USB belum terbaca" | Pastikan alat penerima di mode USB DAC. Sambungkan dulu dari player bawaan sampai bersuara, lalu buka Rimakata tanpa mencabut kabel. Kalau tetap kosong, kirim `jejak.txt` dan laporannya. |
| Suara USB pelan | Naikkan volume di Rimakata. Sejak 1.1.5, angka yang sama lebih pelan daripada di 1.1.4. |
| Suara USB terlalu kencang di angka kecil | Volume DAC terlalu tinggi. Kecilkan di DAC-nya, lalu atur dari sana. |
| Bluetooth tersambung tetapi tidak bersuara | Pastikan versinya 1.1.3 atau lebih baru, lalu naikkan volume; Bluetooth punya volume sendiri. Kalau tetap senyap, kirim `jejak.txt` dari `apps/rimakata`. |
| Equalizer tertulis "Tidak terbaca" | Disc tidak menyimpan kurva preset itu di tempat yang bisa dibaca, jadi lagu diputar tanpa EQ. Buat ulang kurvanya sebagai preset User di Disc. |
| "Bluetooth tidak menyala" | Tutup dan buka lagi Rimakata, lalu coba sekali lagi. Kalau tetap gagal, kirim laporannya. |
| Layar tidak menanggapi sentuhan setelah mati | Tekan tombol daya. Layar sentuh ikut tidur untuk menghemat baterai. |
| Aplikasi macet | Tahan tombol daya 3 detik untuk keluar. |

### Melaporkan masalah
1. Buka **Pengaturan → Cek perangkat**.
2. Tekan dan tahan tiap tombol Disc satu per satu.
3. Ketuk **Simpan laporan**.
4. Buat [issue di GitHub](https://github.com/devarify/rimakata/issues), ceritakan masalahnya dan versi firmware-mu, lalu lampirkan `apps/rimakata/laporan.txt` dari kartu TF.

Kalau Disc memulai ulang, lampirkan `jejak.txt` dan `jejak-restart.txt` dari folder yang sama. Isinya hanya langkah aplikasi dan sisa memori, tanpa nama lagu.

Kalau lagu atau suara gagal, laporan tersimpan sendiri, jadi langkah 1 sampai 3 boleh dilewati. Laporan bisa memuat nama file lagu yang gagal, tetapi tidak nama Wi-Fi atau sandi.

![Pengaturan dan Cek perangkat](gambar/cek.png)

*Gambar di halaman ini diambil dari simulator.*
