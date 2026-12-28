<p align="center"><img src="assets/logo-terang.png" alt="Rimakata" width="360"></p>

# Rimakata

Pemutar musik dengan lirik berjalan untuk Snowsky Disc: album, artis, genre, playlist, lagu yang disukai, antrean, dan lirik yang mengikuti lagu. Setelan Wi-Fi, Bluetooth, dan equalizer diambil dari Disc, jadi tidak perlu diatur dua kali. Dipasang dari kartu TF; firmware tidak diubah.

> **Status 1.4.1:** memutar lagu, lirik lewat Wi-Fi, headphone Bluetooth, USB Audio ke AkLIAM PD6, pengisian baterai, pencarian, lagu tanpa jeda, dan kunci layar sudah terbukti di Disc sungguhan pada versi sebelumnya. **Jangan memakai 1.1.0: pada percobaan pertama, Disc memulai ulang.** Versi 1.1.4 sampai 1.1.7 tidak mengisi baterai selama Rimakata terbuka. Yang baru di 1.4.0 dan 1.4.1 (volume per satu angka, pilihan lama layar, latar lirik, layar kunci dengan sampul, kesehatan baterai, lirik tanpa waktu, dan sumber lirik cadangan), headphone yang menyambung ulang sendiri, tanda petir baterai, kembalinya DAC setelah **Isi baterai**, lanjut otomatis, dan timer tidur **baru lulus pengujian di komputer, belum dicoba di Disc**. Lihat [Yang perlu dipastikan di Disc](#yang-perlu-dipastikan-di-disc).

![Beranda, layar putar, dan lirik](docs/gambar/layar.png)

![Daftar album, isi album, dan playlist](docs/gambar/daftar.png)

![Tiga kartu Bagikan: lirik, info lagu, dan album](docs/gambar/bagikan.png)

![Warna menu, beranda berwarna Langit, dan timer tidur](docs/gambar/warna.png)

![Cari lagu, hasilnya, dan sakelar Lanjut otomatis](docs/gambar/cari.png)

![Kunci layar, halaman Lirik & internet, dan waktu lirik untuk headphone](docs/gambar/saku.png)

![Pilihan layar, latar lirik, dan kesehatan baterai](docs/gambar/pilihan.png)

## Pasang
1. [Unduh rimakata.zip](https://github.com/devarify/rimakata/raw/main/dist/rimakata.zip), ekstrak, lalu salin folder `apps` ke bagian paling luar kartu TF. Jangan memakai tombol **Code → Download ZIP**; isinya kode sumber.
2. Di Disc, buka **Browse files**, masuk ke `apps/rimakata`, ketuk `app.json`, lalu pilih **OK**.
3. Kembali ke layar utama, geser ke **Rimakata**, lalu ketuk.

Langkah ini mengikuti [panduan resmi FiiO untuk memasang aplikasi pihak ketiga](https://view.officeapps.live.com/op/view.aspx?src=https%3A%2F%2Ffiio-firmware.fiio.net%2FDISC%2FDISC%2520Third-Party%2520App%2520Development%2520and%2520Installation%2520Guide.docx) (bahasa Inggris, bergambar).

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
| Ketuk `•••`, atau tahan sebuah lagu | Menu lagu: suka, tambah ke playlist, buka album atau artis, info lagu, bagikan. Dari daftar ada juga putar setelah ini; dari layar putar atau lirik ada timer tidur, volume, equalizer, dan pilih file lirik |
| Ketuk kaca pembesar di beranda | Cari lagu dari judul, artis, atau album. Cukup sebagian kata, spasi boleh dilewat. Tahan tombol hapus untuk mengosongkan |
| Ketuk papan volume yang muncul, atau `•••` → Volume di layar putar atau lirik | Buka halaman volume: geser untuk mengubahnya, atau ketuk − dan + untuk satu angka. Tahan − atau + supaya terus berjalan |
| Tekan tombol volume sekali, dua kali, atau tahan | [Volume](#volume) atau ganti lagu, sesuai pilihanmu di Settings milik Disc |
| Tombol putar | Putar atau jeda, juga saat layar mati |
| Sentuh layar yang sudah mati | Layar menyala dalam keadaan terkunci, supaya tidak terpencet di saku: sampul, judul, dan cincin tipis yang menunjukkan jalannya lagu. Geser ke atas untuk membuka. Kalau didiamkan, layar mati lagi dan setelah itu hanya tombol daya yang menyalakannya. Lamanya bisa diatur, atau kuncinya dimatikan, di **Pengaturan → Layar** |
| Tombol daya | Matikan atau nyalakan layar tanpa kunci, musik tetap berjalan |
| Tahan tombol daya 3 detik | Keluar ke player bawaan |

### Volume
Volume berjalan dari 0 sampai 100, satu angka tiap tekan; dua tekanan cepat dihitung dua. Di colokan headphone dan USB, satu angka berarti sekitar 0,6 dB. Volume colokan, Bluetooth, dan USB diingat sendiri-sendiri.

- **Ingin menahan tombol supaya volumenya terus berjalan?** Di Disc, buka **Settings → System settings → Custom volume settings → Long press**, lalu pilih **Adjust volume**.
- **Muncul "Batas volume Disc"?** Itu batas volume maksimum dari Settings milik Disc. Angkanya bisa berbeda, karena skala Disc sampai 120 dan skala Rimakata sampai 100. Batas 100 di Disc, misalnya, menjadi 83 di sini.
- **Setelah pembaruan dari 1.3.0 atau sebelumnya,** angka volume colokan bisa berubah sekali, misalnya dari 40 menjadi 43. Kerasnya sama; hanya skalanya yang dibuat merata.

## Yang diambil dari setelan Disc
| Setelan di Disc | Di Rimakata |
|---|---|
| Wi-Fi | Jaringan yang tersimpan di Disc langsung dipakai, tanpa mengetik sandi lagi |
| Bluetooth | Headphone yang sudah dipasangkan di Disc muncul di **Pengaturan → Bluetooth** begitu Bluetooth dinyalakan di sana. Yang terakhir dipakai disambungkan sendiri |
| Equalizer | Kurva EQ yang aktif diterapkan juga. Bisa diganti khusus di Rimakata lewat **••• → Equalizer**, tanpa mengubah Disc. Preset bertanda **Mirip** memakai kurva buatan Rimakata |
| Balance, filter DAC, DRE, volume maksimum | Diikuti |
| Fungsi tombol volume | Diikuti |
| Bahasa | Diikuti; bahasa yang belum ada memakai Inggris |
| Favorit dan playlist | Favorit masuk ke **Disukai**, playlist muncul bertanda **Disc** |

Rimakata hanya membaca setelan itu dan tidak pernah mengubahnya. Sebagian besar hasil bacaannya terlihat di **Pengaturan → Setelan dari Disc**. Ubah setelan di Settings milik Disc, lalu buka lagi Rimakata. Satu pengecualian: headphone baru yang dipasangkan lewat Rimakata bisa ikut tersimpan di Disc.

![Bluetooth, setelan dari Disc, dan pengatur waktu lirik](docs/gambar/disc.png)

### Mode Disc
| Mode Disc | Rimakata |
|---|---|
| **Pure Music** | Pakai mode ini |
| Storage | Tidak bisa dibuka, karena kartu sedang dipakai komputer |
| USB Audio | Suara dikirim ke DAC atau DAP di Type-C, lihat [USB Audio](#usb-audio). Sudah bersuara di AkLIAM PD6 |
| USB DAC, AirPlay, penerima Bluetooth | Fungsi itu milik player bawaan dan tidak ada di Rimakata. Kembalikan ke Pure Music dulu. Belum diuji |

### USB Audio
Disc bisa mengirim suara digital lewat Type-C ke alat lain: DAC (pengubah suara digital, biasanya dengan colokan headphone) atau DAP (pemutar musik). Rimakata mengikuti mode yang dipilih di Disc:
1. Di Disc, pilih mode **USB Audio**. Di alat penerima, pilih mode USB DAC, lalu sambungkan kabelnya.
2. Putar satu lagu dari player bawaan sampai terdengar di alat penerima.
3. Tanpa mencabut kabel, buka Rimakata. Nama DAC muncul di **Pengaturan → USB Audio**.

Volume USB terpisah dan mulai dari 25. Untuk mengirim suara tanpa diubah, **kecilkan dulu volume DAC sampai hampir nol**, naikkan volume Rimakata ke 100, matikan equalizer, pastikan **Balance** di Disc berada di tengah, lalu atur kerasnya dari DAC. ReplayGain tetap diterapkan pada lagu yang punya tag-nya, dan terlihat di Info lagu. Batas volume maksimum di Disc tidak berlaku untuk USB. Kalau kabel dicabut, lagu dijeda. Selama DAC terpasang, baterai Disc tidak terisi, karena kabelnya dipakai untuk memberi daya ke DAC. Untuk mengisi, cabut DAC, lalu pilih **Pengaturan → Isi baterai**.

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
5. sumber cadangan, kalau kamu menyalakannya

Judul, artis, dan durasi (selisih kurang dari 3 detik) harus cocok. Kalau meragukan, lirik tidak ditampilkan, jadi lagu dengan tag yang rapi paling mudah ditemukan. Lirik yang diunduh disimpan sebagai `.lrc` di samping lagu, sehingga berikutnya tidak perlu Wi-Fi. File yang sudah ada tidak pernah ditimpa.

**Tanpa waktu, geser sendiri** di atas lirik berarti yang ada baru kata-katanya, tanpa catatan kapan tiap baris dinyanyikan. Lirik seperti itu tidak bergerak sendiri. Ketuk ikon putar ulang di kiri bawah untuk mencari yang sinkron. **Instrumental** berarti lagu itu tercatat memang tidak berlirik.

![Lirik tanpa waktu, halaman Lirik & internet, dan izin Sumber cadangan](docs/gambar/sumber.png)

### Sumber cadangan
Banyak lagu yang tidak ditemukan? Nyalakan **Pengaturan → Lirik & internet → Sumber cadangan**. Lagu yang lirik sinkronnya tidak didapat dari LRCLIB lalu dicari lewat [LRCMux](https://github.com/f1nniboy/lrcmux), yang mencarinya di Deezer, KuGou, YouTube Music, Genius, dan NetEase. Pilihan ini mati sejak awal, karena:
- **Waktunya bisa meleset.** LRCMux memberi tahu judul dan durasi lagu yang dikenalinya, bukan milik lirik yang ditemukannya. Geser dengan ikon pengatur kalau perlu.
- **Datanya pergi ke pihak lain**, yang tidak menyebutkan siapa pengelolanya. Yang dikirim sama dengan yang dikirim ke LRCLIB, lihat [halaman privasi](docs/privasi.md#sumber-cadangan).

Genius dan YouTube tidak dihubungi langsung. API resmi Genius tidak memberi teks lirik, dan API resmi YouTube hanya mengizinkan [mengunduh teks dari video yang boleh kamu sunting](https://developers.google.com/youtube/v3/docs/captions/download). Perbandingan semua sumber yang diperiksa ada di [catatan pengembangan](docs/catatan-pengembangan.md#sumber-lirik-lain).

Lirik terlalu cepat atau lambat? Ketuk ikon pengatur di kiri bawah layar lirik, lalu − atau +. Hanya liriknya yang bergeser, musik tetap berjalan, dan pilihannya diingat untuk lagu itu. Lewat Bluetooth, liriknya bisa mendahului suara di semua lagu: ketuk tulisan **Untuk lagu ini** di atas sampai menjadi **Untuk headphone ini**, lalu geser per 0,1 detik. Cukup sekali untuk tiap headphone. Mengetuk sebuah baris memindahkan lagu ke baris itu.

### Wi-Fi
Jaringan yang sudah tersimpan di Disc dipakai langsung. Jaringan lain bisa ditambahkan di Rimakata. Bila lebih mudah mengetik di PC, buat `apps/rimakata/wifi.txt`: baris pertama nama Wi-Fi, baris kedua sandinya. File itu dihapus begitu Rimakata dibuka, juga kalau isinya tidak bisa dipakai.

Wi-Fi hanya menyala saat mencari lirik atau memilih jaringan. Yang dikirim hanya judul, artis, album, dan durasi lagu yang diputar dan sampai 5 lagu berikutnya di antrean, serta nama dan versi aplikasi. Mau tanpa internet sama sekali? Matikan **Pengaturan → Lirik & internet → Lirik online**. Jaringan khusus WPA3 dan Wi-Fi kantor yang meminta nama pengguna belum didukung.

## Privasi
Rimakata tidak punya akun, iklan, atau pelacakan. Sandi Wi-Fi dibaca dari Disc hanya untuk menyambung, tidak pernah dikirim, dan salinan sementaranya hanya ada di RAM. Di **Pengaturan → Lirik & internet** kamu memilih sendiri: **Lirik online** dan **Pakai Wi-Fi Disc** bisa ditolak, dan **Sumber cadangan** baru dipakai kalau kamu menyalakannya. Daftar lengkap yang dibaca, disimpan, dan dikirim, beserta cara memeriksanya sendiri, ada di [docs/privasi.md](docs/privasi.md).

## Info lagu dan Bagikan
**••• → Info lagu** menampilkan yang biasa dicari audiophile: format dan resolusi (misalnya FLAC 24/96), bitrate, sample rate, bit depth, kanal, rasio kompresi, durasi, dan ukuran file. Untuk lagu yang sedang diputar ada juga sample rate yang dikirim ke DAC, dan apa saja yang mengubah suaranya (equalizer, ReplayGain, balance, volume USB, atau penggandaan sample rate). Angkanya dibaca dari file lagu.

**••• → Bagikan** membuka layar bersih untuk difoto. Kartu lagu yang sedang diputar ikut berganti saat lagu berikutnya mulai; jeda dulu kalau ingin memotretnya dengan tenang. Geser ke samping untuk berpindah di antara tiga kartu:
- **Album:** sampul besar, judul, artis, album, dan resolusi lagu.
- **Info lagu:** tabel bitrate, sample rate, bit depth, dan lainnya.
- **Lirik:** potongan lirik di atas warna sampul, hanya untuk lagu yang sedang diputar. Geser naik atau turun untuk memilih baris. Lirik yang belum ada dicari dulu lewat Wi-Fi.

Dibuka dari layar lirik, kartu lirik tampil lebih dulu, mulai dari baris yang sedang dinyanyikan.

Layar tetap terang selama 3 menit. Ketuk untuk kembali.

## Musik yang tidak terputus
- **Tanpa jeda antar lagu:** lagu berikutnya disiapkan sebelum lagu ini habis, jadi album live dan konser tersambung utuh. Ini berlaku untuk lagu dengan sample rate yang sama. Kalau berbeda, DAC harus diatur ulang dan ada jeda singkat.
- **Lanjut otomatis:** setelah lagu terakhir, musik berlanjut dengan lagu dari artis atau genre yang sama di kartumu, atau lagu lain kalau keduanya tidak ada. Matikan di **Pengaturan → Lanjut otomatis** kalau ingin musik berhenti di akhir daftar.

## Timer tidur, layar, dan baterai
- **Timer tidur:** **••• → Timer tidur** di layar putar. Pilih 15 sampai 90 menit, atau berhenti di akhir lagu. Selama terpasang, ikon bulan dan sisa menitnya tampil di puncak beranda dan layar putar. Kalau memakai menit, cincin tipis di tepi layar putar ikut menyusut. Suara mengecil dalam 12 detik terakhir, lalu lagu dijeda. Disc sendiri tetap menyala.
- **Lama layar menyala:** **Pengaturan → Layar**. Layar mati setelah 15 detik sampai 5 menit tanpa sentuhan (awalnya 30 detik). Untuk lirik yang sedang berjalan ada pilihan sendiri, dari 30 detik sampai tidak mati sama sekali (awalnya 5 menit).
- **Layar kunci:** di halaman yang sama ada lama tampilnya (5 sampai 60 detik), dan apakah layar langsung terkunci begitu mati atau baru setelah 5 sampai 60 detik.
- **Latar lirik:** warna album, sampul yang diburamkan, hitam, atau salah satu dari delapan warna gelap. Buka dari **Pengaturan → Layar**, atau lewat `•••` di layar lirik.
- **Warna menu:** **Pengaturan → Layar → Warna menu**, delapan pilihan. Layar putar tetap mengikuti warna sampul.
- **Baterai:** persennya tampil di puncak beranda dan layar putar, dengan peringatan di 20% dan 10%.
- **Kesehatan baterai:** **Pengaturan → Baterai** menampilkan suhu, arus, tegangan, dan kapasitas yang masih tersisa dibandingkan baterai baru (1.450 mAh). Kapasitas itu dihitung dari arus yang lewat, jadi baru muncul setelah baterai terisi atau terpakai 20% selagi Rimakata terbuka. Anggap sebagai perkiraan; angkanya bisa meleset beberapa persen.

## Yang perlu diketahui
- **Format:** FLAC, MP3, WAV, M4A, AAC, OGG, Opus, APE, WMA, AIFF. Lagu WMA tampil dengan nama file dan foldernya, karena tag WMA belum dibaca.
- **Belum ada:** DSD dan streaming. Pilihan gain tinggi atau rendah di Disc belum diikuti.
- **Playlist** disimpan sebagai file `.m3u8` di `apps/rimakata/playlist`. File `.m3u` dan `.m3u8` lain di kartu ikut tampil, tetapi tidak diubah.
- **Pencarian** hanya bisa diketik dengan huruf Latin. Huruf beraksen tetap ketemu: "beyonce" menemukan Beyoncé.
- **ReplayGain** diterapkan bila tag-nya ada di lagu. Info lagu menunjukkannya.
- **Sampul:** JPEG sampai kira-kira 8.000 × 8.000 piksel bisa dipakai. PNG di atas kira-kira 1.500 × 1.500 piksel tidak dibuka, supaya memori Disc tidak habis; albumnya memakai gambar pengganti.
- **Mode aman:** kalau Rimakata terputus dalam menit pertamanya, pembukaan berikutnya tidak langsung memutar lagu dan tidak membaca sampul baru. Setelah satu menit berjalan baik, atau ditutup seperti biasa, semuanya kembali normal.
- **Bluetooth terputus:** lagu dijeda, tidak dilanjutkan lewat colokan headphone, lalu headphone dicoba disambungkan lagi selama beberapa menit. Setelah tersambung, tekan putar untuk melanjutkan. Kalau layar sedang mati, pemberitahuannya muncul saat layar dinyalakan.
- **Membuka Rimakata dengan headphone Bluetooth:** lagu yang sedang diputar menunggu sampai headphone tersambung, jadi awalnya tidak terlewat. Kalau headphone tidak menjawab, lagu berlanjut lewat colokan. Tekan putar kalau tidak mau menunggu.
- **Player bawaan berhenti** selama Rimakata terbuka dan kembali saat Rimakata ditutup. Ini aturan firmware: hanya satu yang bisa memakai layar dan suara. Untuk kembali, tahan tombol daya 3 detik atau pilih **Pengaturan → Keluar ke player Disc**.
- **Melanjutkan:** lagu dan posisi terakhir diingat saat aplikasi dibuka lagi. Antreannya disusun ulang dari album atau playlist yang sama; lagu dari **Putar setelah ini** atau **Lanjut otomatis** tidak ikut.
- **Mengisi baterai:** selama Rimakata terbuka, Rimakata yang mengatur pengisian, dengan perintah yang sama seperti firmware. Petir di ikon baterai berarti pengisi daya terpasang:
  - **Isi hijau:** baterai sedang terisi.
  - **Isi putih:** pengisian ditahan. Batas 80% aktif di Settings milik Disc dan sudah tercapai ("Pengisian dibatasi 80%"), atau baterai di atas 55 °C atau di bawah 0 °C ("Pengisian ditunda: suhu"). Untuk mengisi sampai penuh, matikan batas itu di Settings milik Disc.
- **Mengisi di mode USB Audio:** cabut DAC, lalu pilih **Pengaturan → Isi baterai**. Untuk memakai DAC lagi, cabut pengisi daya, keluar dari Rimakata, putar lagu dari player bawaan sampai terdengar di DAC, lalu buka Rimakata lagi. Kembalinya DAC ini belum dicoba di Disc.
- **Hemat baterai:** layar redup, lalu mati sendiri setelah 30 detik, atau 5 menit di layar lirik. Saat mengetik, paling cepat semenit. Lamanya bisa diganti di **Pengaturan → Layar**. Sekitar semenit setelah layar mati sendiri, layar sentuh ikut tidur; nyalakan dengan tombol daya.
- **Bahasa:** mengikuti Disc bila terbaca. Disc tidak punya bahasa Indonesia, jadi Rimakata terbuka dalam bahasa Inggris; ganti di **Settings → Language**. Pilihannya Indonesia, Inggris, Mandarin sederhana, dan Mandarin tradisional.

## Yang perlu dipastikan di Disc
Pada pemakaian pertama, mulai dengan volume rendah dan periksa:
- [x] aplikasi terpasang, terbuka, dan sentuhan bekerja
- [x] lagu terputar, Wi-Fi tersambung, dan lirik muncul (1.0.1)
- [x] terbuka tanpa memulai ulang Disc (1.1.1 sampai 1.1.6, 3 sampai 20 menit)
- [x] headphone Bluetooth tersambung dan bersuara (1.1.3)
- [x] DAC atau DAP di Type-C muncul dan bersuara di mode USB Audio (AkLIAM PD6)
- [x] halaman volume dengan penggeser (1.1.7)
- [x] di mode USB Audio, baterai terisi lewat **Isi baterai** selama Rimakata terbuka (1.2.0)
- [x] pencarian menemukan lagu (1.2.0)
- [x] headphone Bluetooth tersambung dalam 2 sampai 3 detik setelah Bluetooth menyala; sebelumnya sekitar 27 detik (1.3.0)
- [x] sentuhan pada layar yang mati hanya menampilkan layar kunci (1.3.0)
- [x] di mode Pure Music, baterai terisi begitu pengisi daya dipasang (1.3.0)
- [x] lagu berikutnya mulai tanpa jeda (1.2.1 lewat USB Audio, 1.3.0 lewat Bluetooth)
- [ ] volume berubah satu angka tiap tekan, juga saat ditekan cepat, dan lewat USB langsung terdengar (1.4.0)
- [ ] pindah lagu dan jeda pendek lewat Bluetooth tidak lagi diikuti senyap 2 detik (1.4.0)
- [ ] lama layar menyala, layar kunci, dan latar lirik mengikuti pilihan di **Pengaturan → Layar** (1.4.0)
- [ ] kesehatan baterai muncul di **Pengaturan → Baterai** setelah terisi atau terpakai 20% (1.4.0)
- [ ] lirik tanpa waktu tampil dan bisa digeser, dan sumber cadangan menemukan lagu yang tidak ada di LRCLIB (1.4.0)
- [ ] headphone yang dimatikan lalu dinyalakan lagi tersambung sendiri, dan lagunya tetap dijeda
- [ ] petir di ikon baterai muncul begitu pengisi daya dipasang, dan hilang begitu dicabut (1.2.1)
- [ ] DAC kembali terbaca setelah **Isi baterai** dan Rimakata dibuka lagi
- [ ] pertanyaan volume muncul di atas 40, dan suara USB naik pelan saat DAC tersambung
- [ ] musik berlanjut sendiri setelah lagu terakhir
- [ ] timer tidur menjeda lagu, dan volume kembali seperti semula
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

Ada yang tidak sesuai? Lihat `apps/rimakata/laporan.txt` di kartu TF. Laporan itu tersimpan sendiri saat lagu atau suara gagal. Untuk masalah lain, buka **Pengaturan → Cek perangkat**, tekan dan tahan tombol putar dan kedua tombol volume satu per satu, lalu ketuk **Simpan laporan**. Jangan menahan tombol daya, karena itu menutup Rimakata. Isinya memuat nama file lagu yang terakhir diputar, tetapi tidak nama Wi-Fi maupun sandi.

## Membangun sendiri
Di Linux atau WSL2 (Ubuntu, x86_64):

```sh
tools/siapkan.sh     # unduh SDK dan bahan lain ke ~/rimakata-dev
make -j8 package     # hasil di dist/apps/rimakata
make -j8 test        # semua pengujian di PC
bash tests/mips.sh ~/rimakata-dev/sdk dist/apps/rimakata/rimakata \
  ~/rimakata-dev/qemu/root/usr/bin/qemu-mipsel-static ~/rimakata-dev/build/mips
```

Perintah terakhir memeriksa biner dan menjalankan kode inti serta pemutar sebagai kode MIPS. Hasilnya selalu sama untuk kode yang sama; bandingkan dengan [dist/SHA256SUMS](dist/SHA256SUMS). Rancangannya ada di [docs/rancangan.md](docs/rancangan.md), dan perjalanan pengerjaannya di [docs/catatan-pengembangan.md](docs/catatan-pengembangan.md).

## Lisensi
Kode Rimakata berlisensi [MIT](LICENSE). Karya pihak lain yang dipakai tetap mengikuti lisensinya masing-masing, lihat [LISENSI.txt](LISENSI.txt). `libdisc_hw.so.1` disertakan sesuai petunjuk [SDK Snowsky Disc](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application) untuk aplikasi yang dibagikan; SDK itu sendiri belum mencantumkan lisensi. Rimakata bukan produk resmi FiiO.

Terima kasih kepada [Disc Albums](https://github.com/pipe-code/disc-albums) (MIT), yang catatannya menjelaskan cara decoder dan tombol Disc bekerja. Kodenya tidak dipakai di sini.
