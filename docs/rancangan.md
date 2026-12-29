# Rimakata: rancangan

Pemutar musik lengkap dengan lirik berjalan untuk Snowsky Disc (dual CS43131), dipasang dari kartu TF. Dokumen ini menjelaskan versi 1.7.0. Alasan dan riwayatnya ada di [catatan pengembangan](catatan-pengembangan.md).

**Tujuan:** dari "ingin dengar" ke "sudah terputar" secepat mungkin, dengan lirik yang pas.
**Bukan tujuan:** streaming dan mengubah setelan Disc.
**Batas:** firmware tidak diubah. Saat aplikasi dibuka, firmware menghentikan player bawaan, dan memulihkannya saat aplikasi ditutup. Karena itu menerima Bluetooth, AirPlay, dan USB DAC tidak mungkin dari dalam aplikasi.

## Pendekatan
| Pilihan | Hasil |
|---|---|
| **C + LVGL dari SDK (dipilih)** | Ringan, gaya sama dengan contoh resmi, memakai decoder firmware |
| Mengendalikan player bawaan | Ditolak: belum ada antarmukanya, perlu mengubah firmware |
| Decoder sendiri | Ditolak: menggandakan yang sudah ada di firmware. Satu pengecualian: DSD, lihat [DSD](#dsd) |

## Layar
| Layar | Isi |
|---|---|
| Pembuka | Logo selebar layar dan nama aplikasinya. Enam puluh garis di tepinya menyala satu per satu mengikuti persiapan yang sudah selesai. |
| Beranda | Enam petak: Disukai, Playlist, Album, Artis, Genre, Lagu. Pencarian, pengaturan, dan status baterai di atas. |
| Cari | Papan ketik. Jumlah lagu yang cocok terlihat sejak huruf pertama. Kembali dari hasilnya membawa ke ketikan semula. |
| Daftar | Album, artis, genre, dan playlist. Album, artis, dan semua lagu bisa digulir cepat per huruf di tepi kanan bila isinya lebih dari 24. Halaman playlist dimulai dengan dua daftar yang terisi sendiri: Baru ditambahkan dan Sering diputar. |
| Isi daftar | Sampul, tombol putar dan acak, lalu lagunya. Titik tiga atau tekan lama membuka menu lagu. Halaman Lagu punya satu tombol lagi: folder. |
| Folder | Folder di dalamnya menurut abjad, lalu lagu yang ada langsung di sana. Folder yang memuat lagu yang sedang diputar diberi warna. |
| Putar | Sampul memenuhi layar, judul, garis waktu, putar/jeda, sebelumnya, berikutnya, acak, ulangi, suka, menu, lirik, antrean. Baris status di puncak: baterai, dan timer tidur bila terpasang. Untuk lagu yang lebih dari 20 menit, tombol sebelumnya dan berikutnya diganti mundur dan maju 15 detik. |
| Lirik | Baris yang dinyanyikan berwarna putih dan berada di tengah. Ketuk sebuah baris untuk pindah ke sana. Lirik tanpa waktu tampil putih semuanya, digeser sendiri, dan tempatnya diingat selama lagunya sama; ikon pengatur diganti ikon untuk mencari lagi. |
| Antrean | Urutan lagu berikutnya. "Lalu lagu sejenis" di bawah judulnya berarti Lanjut otomatis menyala. |
| Info lagu | Judulnya resolusi (FLAC 24/96), lalu bitrate, sample rate, bit depth, kanal, kompresi, durasi, ukuran, keluaran, dan apa yang diubah pada suara |
| Bagikan | Satu menu, tiga kartu tanpa tombol untuk difoto: album, info lagu, dan lirik. Geser ke samping untuk berpindah; dari layar lirik, kartu lirik tampil dulu. Kartu lirik mencari liriknya sendiri bila belum ada. Bila dibuka untuk lagu yang sedang diputar, kartunya ikut berganti dengan lagu; kartu lagu lain tetap. Layar terang 3 menit; ketuk untuk kembali. |
| Timer tidur | 15, 30, 45, 60, 90 menit, atau akhir lagu. Di bawah judulnya tertulis bahwa sesudahnya Disc mati |
| Crossfeed | Mati, Ringan, Sedang, Kuat |
| Volume | Angka besar, penggeser, serta − dan + yang bisa ditahan |
| Layar kunci | Sampul sebagai piringan, dengan jam di kirinya dan menit di kanannya. Cincin tipis di tepi piringan menunjukkan jalannya lagu, dan warna sampul yang diburamkan memenuhi latar. Di bawahnya judul, artis, dan gembok dengan "Geser ke atas". |
| Pengaturan | Bluetooth, USB Audio, isi baterai (hanya di mode USB Audio tanpa DAC), equalizer, crossfeed, Wi-Fi, Setelan dari Disc, jaga telinga, lanjut otomatis, layar, baterai, bahasa, lirik & internet, cek perangkat, tentang Rimakata, keluar |
| Pengaturan → Layar | Waktu layar mati, waktu untuk lirik, kunci layar beserta lama tampil dan kapan mulai mengunci, latar lirik, ukuran lirik, warna menu |
| Pengaturan → Lirik & internet | Lirik online, sumber cadangan, dan Wi-Fi milik Disc. Di bawah tiap pilihan tertulis akibatnya. Menyalakan sumber cadangan meminta persetujuan; mematikannya tidak. |
| Latar lirik | Sebelas pilihan melingkar, dengan contoh di tengah. Juga ada di menu `•••` layar lirik. |
| Ukuran lirik | Tiga lingkaran berisi "Aa" sebesar hurufnya, dan sebuah kalimat contoh. Juga ada di menu `•••` layar lirik. |
| Warna menu | Delapan warna melingkar mengikuti layar bulat, dengan contoh di tengah |
| Pengaturan → Tentang Rimakata | Logo, versi, alamat proyek, dan lisensinya di atas latar logo, dengan satu tombol: **Cek pembaruan**. Hasilnya tampil di tempat yang sama. Garis di tepinya berputar selama memeriksa, dan terisi mengikuti unduhan. |
| Pengaturan → Baterai | Kesehatan, suhu, arus, tegangan, siklus bila alat menghitungnya, dan batas isi |

Bilah kecil di bawah layar koleksi menunjukkan lagu yang sedang diputar. Baris daftar menyempit mengikuti tepi bulat, sehingga tidak ada teks yang terpotong. Di baris yang sempit, judul didahulukan dan keterangan kanan disembunyikan.

## Gerakan dan tombol
| Gerakan | Layar putar | Layar lirik | Layar lain |
|---|---|---|---|
| Geser kiri / kanan | Lagu berikutnya / sebelumnya | Sama | Buka layar putar (dari koleksi) / kembali |
| Geser atas | Buka lirik | Menggulir | Menggulir |
| Geser bawah | Kembali | Menggulir; kembali bila belum ada lirik | Menggulir |

- **Geser ke kanan dari tepi kiri** (56 piksel dari tepi bulat): kembali di semua layar, seperti player bawaan. Papan ketik dikecualikan supaya ketikan yang tergeser tidak menutupnya. Panah di atas tetap ada.
- **"Sebelumnya"** pada tombol layar: setelah 3 detik, lagu kembali ke awal dulu. Lagu pertama selalu kembali ke awalnya sendiri, kecuali Ulangi semua menyala. Pada lagu panjang tombolnya melompat 15 detik; geseran jari dan tombol fisik tetap mengganti lagu.
- **Garis waktu:** menarik jari jauh dari garis membatalkannya. Usapan naik atau turun yang dimulai di garis tetap dianggap usapan, begitu juga usapan cepat ke samping (kurang dari 250 ms).
- **Layar redup:** sentuhan pertama menerangkan layar. Tombol tetap bekerja, tetapi garis waktu dan baris lirik tidak, supaya lagu tidak meloncat hanya karena layarnya ingin dilihat.
- **Tombol volume:** sekali, dua kali, dan tahan mengikuti pilihan di Settings Disc. Sekali mengubah volume satu angka. Dua tekanan cepat datang sebagai satu kejadian dari driver, jadi dihitung dua angka supaya tidak ada yang hilang. Selama ditahan, satu angka tiap ulangan, dan dua angka setelah sepuluh ulangan. Bila dipakai mengganti lagu, Vol+ = sebelumnya dan Vol− = berikutnya.
- **Tombol daya:** mematikan layar yang menyala, dan menyalakan layar yang mati dalam keadaan terkunci. Musik tetap berjalan. Ditahan 3 detik: keluar.
- **Kunci layar:** sentuhan atau tombol daya yang membangunkan layar hanya menampilkan layar kunci. Tidak ada yang bisa ditekan; geser ke atas (80 piksel, dua kali lebih tegak daripada mendatar, paling lama 4 detik) membukanya, dan tulisan petunjuknya ikut naik bersama jari. Halamannya digambar sejak jari menyentuh, jadi yang ada di bawahnya tidak pernah terlihat. Gesekan kain tidak memperpanjang nyala layar: setelah 8 detik (bisa diganti) layar dan panel sentuhnya tidur, dan hanya tombol daya yang membangunkannya. Tombol itu pun tidak membuka kuncinya, karena di saku ia bisa ikut tertekan. Lampu layar baru dinyalakan penuh setelah layar kunci selesai digambar, jadi halaman yang tadi terbuka tidak sempat terlihat. Layar bisa langsung terkunci begitu mati, atau baru setelah beberapa detik.

## Warna dan huruf
Koleksi memakai dasar hitam, huruf putih, dan satu aksen pilihan pengguna: Koral `#FF86A5` (awal), Jingga, Madu, Limau, Mint, Langit, Lavender, atau Perak. Warna petak dan abu-abunya dihitung dari aksen itu (`draw_theme`). Layar putar mengambil warna dari sampul. Layar lirik memakai warna sampul yang lebih pekat sebagai latar, atau pilihan pengguna: sampul yang diburamkan, hitam, atau warna gelap dari salah satu tema. Kontras huruf putih terhadap setiap latar lebih dari 4, dan baris yang akan datang sedikitnya 3. Sampul yang diburamkan (`cover_scene_make`) dihitung dari 9 × 9 titik, jadi murah, lalu digelapkan ke arah tepi. Hurufnya Red Hat Display, ikonnya Material Icons Round, dan aksara Asia memakai huruf milik firmware.

## Aturan perilaku
- **Pembukaan:** logo digambar sebelum apa pun yang lain (`ui_welcome`), dan hanya memakai huruf milik aplikasi. Setelah itu decoder dimuat, lalu setelan, koleksi, dan utas-utasnya disiapkan (`ui_start`). Logo hilang begitu halaman pertama siap; tidak pernah ditahan lebih lama. Tidak ada langkah yang menunggu kartu selesai menulis, dan penguncian program di memori baru dikerjakan setelah halaman pertama tampil. Ketukan di atas logo dibuang, supaya tidak mengenai halaman yang belum terlihat saat diketuk.
- **Lirik**, urutan sumber: pilihan pengguna, `.lrc` di samping lagu, lirik di dalam file, LRCLIB lewat Wi-Fi, lalu sumber cadangan bila diizinkan. Judul, artis, dan durasi (selisih kurang dari 3 detik) harus cocok. Hasil unduhan disimpan sebagai `.lrc` di samping lagu dan tidak pernah menimpa file yang ada.
- **Ukuran lirik:** 25, 30, atau 40 piksel. Baris yang lebih dari satu layar pada ukuran itu, atau yang salah satu katanya lebih lebar daripada layarnya, memakai ukuran di bawahnya. Yang tidak muat pada 25 piksel pun memakai 18. Kata baru dipotong bila pada ukuran terkecil masih terlalu lebar, dan selalu di antara dua huruf. Lirik tanpa waktu memakai 18, 22, atau 25 piksel, dan tetap di bagian yang sedang dibaca saat ukurannya diganti, juga bila liriknya satu baris panjang. Baris tidak pernah dimulai dengan tanda penutup seperti `。` atau `，`.
- **Lirik tanpa waktu** baru dipakai bila yang sinkron tidak ada, dan boleh berasal dari rekaman yang durasinya berbeda sampai sepertiga: kata-katanya tetap sama. Yang diunduh disimpan di memori Disc, tidak di samping lagu, supaya tidak menghalangi lirik sinkron yang datang kemudian. Lagu yang tercatat instrumental tidak dicari lagi.
- **Sumber cadangan** (LRCMux) hanya ditanya setelah LRCLIB tidak punya lirik sinkron atau tidak menjawab. Yang sudah dijawab satu sumber diingat, jadi hanya sumber yang belum ditanya yang dihubungi lagi. Waktunya hanya diterima bila baris terakhirnya masih di dalam lagu, karena durasi yang disebut layanan itu bukan durasi lirik yang ditemukannya.
- **Sopan kepada server:** jeda seperempat detik antar lagu, dan `Retry-After` dituruti; tanpa angka itu, server yang menjawab 429 atau 503 dibiarkan semenit. Bila tidak ada yang boleh ditanya, Wi-Fi tidak dinyalakan. Lagu yang tidak ditemukan baru dicari lagi setelah 14 hari, kecuali diminta. Jam Disc kadang kembali ke tahun 2020; selama begitu, yang dihitung 10 kali putar.
- **Izin yang ditarik berlaku seketika:** pencarian yang sedang berjalan dihentikan, juga untuk lagu-lagu berikutnya di antrean. Di luar layar lirik dan kartu lirik tidak ada yang dicari.
- **Jawaban server tidak dipercaya:** paling besar 1 MB, paling banyak 5.000 bagian (sejuta bagian kecil akan menghabiskan memori), dan lirik yang disimpan paling besar 100 KB. Waktu tanpa satu kata pun tidak dianggap lirik.
- **Tanpa Wi-Fi:** tawarkan sambung Wi-Fi (utama) atau buka file `.lrc`.
- **Sinkron:** satu posisi untuk waktu, garis waktu, dan lirik, dihitung dari suara yang benar-benar sudah keluar. Bila pengguna menggulir lirik, layar menunggu 3 detik sebelum kembali ke baris yang dinyanyikan.
- **Pengatur waktu lirik:** langkah 0,5 detik sampai ±10 detik, disimpan per lagu. Lewat Bluetooth ada geseran kedua per headphone, dengan langkah 0,1 detik, yang dijumlahkan dengan geseran lagunya. Hanya kata-katanya yang bergeser; suara tidak pernah disentuh.
- **Buka/tutup:** lagu, posisi, layar, dan perangkat Bluetooth terakhir dipulihkan. Antrean disusun ulang dari sumbernya. Data rusak diabaikan.
- **Suara:** setiap berhenti atau pindah posisi, PCM ditutup dan disiapkan dari awal. PCM yang sudah dihentikan tidak boleh dipakai lagi. Bluetooth adalah pengecualian: headphone butuh hampir 2 detik untuk memulai aliran baru, jadi alirannya dibiarkan terbuka saat pindah lagu atau posisi, dan diisi senyap sampai 20 detik setelah jeda. Yang dijaga isi penyangga di sisi Disc, bukan tundaan yang dilaporkan headphone, supaya aliran tidak kehabisan data. Senyap itu tidak ikut dihitung dalam posisi lagu.
- **Tanpa jeda:** antarmuka memberi tahu pemutar lagu berikutnya. Begitu lagu habis dibaca, suaranya masih menunggu di penyangga (500 ms; lewat Bluetooth 200 ms; lewat USB pada sample rate tinggi 80 sampai 200 ms); pada saat itu decoder ditutup dan dibuka untuk lagu berikutnya. PCM tidak pernah berhenti. Judul dan lirik baru berganti saat lagu barunya benar-benar terdengar. Bila sample rate berbeda atau filenya gagal dibuka, lagu selesai seperti biasa.
- **Lagu panjang** (`LONG_MS`, 20 menit): tempatnya ditulis ke `tempat` saat lagunya ditinggalkan, untuk paling banyak 100 lagu, dan hanya bila letaknya antara semenit pertama dan semenit terakhir. Lagu itu berlanjut dari sana bila pengguna yang memilihnya; bila gilirannya datang sendiri di antrean, ia mulai dari awal. Dari mana ia berlanjut selalu diberitahukan. Lagu yang mulai sendiri tidak menghapus tempat yang lama dalam semenit pertamanya, dan mengetuknya saat itu membawanya ke sana. Geseran mundur di lagu pertama antrean mengulangnya dari awal, dan memberi tahu tempat yang tadi supaya bisa kembali.
- **Folder** (`src/folders.c`): disusun dari daftar koleksi, jadi kartunya tidak dibaca lagi. Puncaknya adalah folder terdalam yang memuat semua lagu. Tombol besar memutar semua yang ada di bawahnya; mengetuk sebuah lagu memutar lagu-lagu yang ada langsung di folder itu.
- **Urutan acak** disimpan sebagai angka awalnya dan lagu pertamanya (`urutan` di `terakhir`), bukan sebagai daftar. Dibuka lagi, urutannya dihitung ulang sama persis, selama jumlah lagu di sumbernya masih sama; kalau tidak, dibuat yang baru. Tempat lagunya di daftar juga disimpan (`ke`), karena sebuah lagu bisa ada dua kali di sana.
- **Crossfeed** (`eq_cross` di `src/eq.c`): sisi yang lain ditambahkan setelah disaring sampai 650 atau 700 Hz, 9,5 dB, 6 dB, atau 4,5 dB lebih pelan, dan sisi sendiri dinaikkan di atas batas itu supaya warnanya tetap. Penyaringnya mengikuti gagasan bs2b milik Boris Mikhaylov, dengan kode sendiri. Penyaringnya sekaligus memberi tundaan kecil seperti jarak kedua telinga. Suaranya diturunkan 1 dB, supaya rekaman yang sudah ditekan sampai batasnya tidak terpotong. Mengganti kekuatannya memudar dalam 1.024 frame, bersama equalizer. Selama mati, tidak ada satu bit pun yang berubah.
- **Lanjut otomatis:** 20 detik sebelum lagu terakhir habis, sampai 20 lagu ditambahkan ke antrean: paling banyak 10 dari artis yang sama, sisanya dari genre yang sama, atau sembarang bila keduanya tidak ada. Lagu yang sudah ada di antrean tidak diulang. Tidak berlaku saat Ulangi aktif atau timer "akhir lagu ini" terpasang.
- **Pencarian** (`src/search.c`): semua kata harus ada di judul, artis, atau album. Awal kata didahulukan, lalu judul sebelum artis sebelum album. Aksen, tanda baca, dan spasi diabaikan.
- **Baru ditambahkan** (`library_newest`): 100 lagu menurut waktu filenya ditulis ke kartu. Lagu satu album yang datangnya berjarak paling lama satu jam dianggap datang bersama, dan tetap dalam urutan albumnya. Sebagian komputer menyalin juga tanggal lama filenya; karena itu lagu yang belum ada pada pembacaan sebelumnya dianggap lebih baru daripada semua yang sudah ada. Aturan itu hanya dipakai bila paling sedikit separuh lagu yang dikenal masih ada; kalau tidak, itu kartu lain, dan yang berlaku adalah tanggal di kartunya. File yang sama di folder lain, dengan nama, ukuran, dan waktu ubah yang sama, adalah lagu yang dipindah: waktunya dibawa, tag-nya dibaca lagi. Huruf besar dan kecil tidak dibedakan, sama seperti di kartunya. Waktunya disimpan di kolom paling belakang daftar koleksi, supaya 1.6.0 tetap bisa membaca daftar itu. Kalau kartunya dilepas di tengah pembacaan, hasilnya dibuang.
- **Sering diputar** (`src/plays.c`): 50 lagu. Sebuah lagu dihitung sekali setelah setengahnya benar-benar terdengar, paling lama empat menit, atau semenit bila panjangnya tidak diketahui. Jeda dan lompatan tidak ikut dihitung. Setiap 1.000 hitungan, semuanya dibagi dua, supaya selera yang sekarang tidak harus mengejar yang lama. Lagunya dikenali dari hash letak filenya, jadi namanya tidak tersimpan. Di jumlah yang sama, yang terakhir didengar di atas. Karena urutannya berubah terus, antreannya mengingat kapan ia dibuat (`sejak` di `terakhir`). Saat aplikasinya dibuka lagi, lagu yang terdengar sesudah itu ditaruh di depan menurut urutan dengarnya, jadi yang berikutnya tetap lagu yang belum diputar.
- **Yang diputar dari sebuah halaman adalah yang tampil di sana**, juga kalau isi daftarnya sudah berubah: **Sering diputar** bisa berganti urutan selagi halamannya terbuka.
- **Mengetuk lagu yang sedang diputar atau dijeda** melanjutkannya dari tempatnya. Kalau diketuk di daftar lain, daftar itu yang menjadi antreannya.
- **Bluetooth putus atau kabel DAC dicabut:** lagu dijeda, tidak dilanjutkan lewat colokan. Pemberitahuan yang datang saat layar mati ditampilkan begitu layar menyala.
- **Menyambung ulang Bluetooth** (`src/bt.c`): tiap 3 detik daftar sambungan ditanyakan langsung ke kernel, tanpa menjalankan program lain. Kalau headphone hilang dua kali berturut-turut, sambungannya dianggap putus, lalu dicoba lagi tujuh kali dengan jeda dari 3 detik sampai semenit. Setelah itu Rimakata tidak lagi memanggil, tetapi tetap menerima headphone yang menyambung sendiri. Lagu tetap dijeda sampai pengguna menekan putar. Memutus dari halaman Bluetooth menghentikan semuanya.
- **Gangguan suara Bluetooth** tidak memutus headphone: aliran yang kehabisan data disiapkan ulang, dan kalau jalurnya hilang, jalur itu diminta lagi pada sambungan yang sama.
- **Menyalakan Bluetooth** (`src/bt.sh`): sebagian besar waktunya dipakai untuk mengirim firmware ke chip-nya. Bila pemuat milik Disc bisa melakukannya dengan kecepatan penuh (`--use_baudrate_for_download`), cara itu dicoba dulu, paling lama 8 detik. Kalau cara itu, atau apa pun sesudahnya, gagal, itu langsung diingat (`bt-pelan`) dan cara lama yang dipakai, paling lama 25 detik. Selama menyala, mengetuk barisnya hanya menjawab "Menyalakan…"; yang membatalkannya hanya **Batal** di bawahnya.
- **Dibuka dengan headphone Bluetooth terakhir:** lagu menunggu sampai headphone tersambung, atau berlanjut lewat colokan bila percobaan pertama gagal. Selama itu layar putar menulis "Menunggu headphone…" di tempat nama artis, dan halaman lain menampilkannya sebagai pesan. Keduanya hilang begitu penantiannya selesai.
- **Privasi:** gabungan jaringan Wi-Fi hanya ditulis ke RAM. Lirik online dan Wi-Fi dari Disc bisa dimatikan, dan sumber cadangan mati sejak awal. Rinciannya di [privasi](privasi.md).
- **USB Audio** (`src/port.c`): Rimakata tidak pernah menyalakan daya 5 V ke luar dan tidak mengubah arah port sendiri. Bila Disc sudah di mode USB Audio, portnya dibiarkan, lalu kartu suara `USB-Audio` dipakai begitu muncul. Volume awal 25; di 100 tanpa equalizer, ReplayGain, dan balance, setiap bit sama dengan isi file.
- **Menulis playlist ke kartu** memakai urutan yang sama dengan pembaruan (`replace_on_card` di `src/util.c`): file baru ditulis penuh di samping yang lama, namanya diganti, lalu kartunya disimpan sebelum file lama dilepas. Kapan pun dayanya putus, yang ada adalah playlist lama atau yang baru, utuh.
- **Mengisi baterai:** `power_manage: "n"` membuat aplikasi bertanggung jawab atas pengisian. Di mode selain USB Audio, Rimakata mengirim perintah yang sama dengan pengawas firmware, termasuk batas 80%. Seperti di layar pengisian firmware, baterai hanya diisi pada 0 sampai 55 °C. Di mode USB Audio port memberi daya, jadi tidak ada yang diisi. Arahnya hanya dibalik bila pengguna memilih **Isi baterai** dan menyetujui pertanyaannya, dengan dua perintah yang juga dipakai pengawas firmware; membaliknya kembali diserahkan ke player bawaan, karena perintahnya tidak diketahui. Colokan baru diperiksa sedetik setelah dibuka, karena sesaat setelah dibalik masih ada sisa 5 V dari Disc sendiri. Kalau Disc masih memakai pendaftaran lama (`"y"`), Rimakata tidak menyentuhnya.
- **Volume:** satu angka selalu mengubah sesuatu: 0,6 dB di colokan dan USB (0,9 dB di atas 80 untuk colokan), dan mengikuti hitungan BlueALSA di Bluetooth. Lewat USB, volume dikerjakan pada suaranya sendiri, dan setengah detik suara sudah menunggu di driver. Karena itu suara yang menunggu diminta kembali dari kernel (`SNDRV_PCM_IOCTL_REWIND`), diberi volume baru, lalu dikirim ulang; 70 ms yang paling dekat dibiarkan. Driver yang menolak dibiarkan seperti semula. Aliran baru (lagu lain, lompatan, atau lanjut dari jeda) mulai dari keras yang terakhir terdengar, bukan dari keras suara yang masih menunggu. Batas volume Disc diterjemahkan ke skala Rimakata, sehingga kerasnya untuk colokan sama seperti di 1.3.0. Kalau batas itu tercapai, pesannya tampil supaya tombolnya tidak terlihat rusak. Tombol memunculkan papan kecil yang tidak bisa digeser, supaya tidak terpencet. Ketukan di papan itu, atau `•••` → Volume, membuka halaman dengan penggeser. Volume mengikuti jarak geser jari, bukan tempat yang disentuh, jadi ketukan tak sengaja tidak pernah mengeraskan suara. Batas volume Disc dan batas 40 untuk USB tetap berlaku.
- **Jaga telinga:** volume DAC tidak terlihat dari Disc, jadi volume USB di atas 40 (−36 dB) harus disetujui sekali tiap sambungan. Sebelum dijawab, volume ditahan di 40; mundur berarti tidak, dan layar mati menunda pertanyaannya. Setelah disetujui volumenya menjadi 41, atau angka terakhir yang dipakai pada kunjungan sebelumnya; sisanya diputuskan pengguna sendiri. Volume USB berjarak 0,6 dB per angka, naik paling cepat 15 dB per detik, dan turun dalam sekejap tanpa bunyi tik (paling cepat 2.400 dB per detik). Pengingat istirahat setelah 60 menit; jeda 5 menit mengulang hitungan.
- **Jam di layar kunci** (`src/clock.c`): jam Disc bisa kembali ke tahun 2020 begitu dinyalakan, dan mengubahnya bukan urusan aplikasi. Selama jam itu lebih awal dari `BUILD_TIME`, Rimakata tidak memakainya dan membaca jam dari baris `Date` di jawaban server yang memang sudah dihubungi dan sertifikatnya sudah diperiksa, lalu dihitung maju dengan jam kernel yang tetap berjalan selagi Disc tidur (`CLOCK_BOOTTIME`). Tanggal sebelum `BUILD_TIME` dibuang. Yang lebih awal sampai dua menit dari yang sudah diketahui juga, karena GitHub menyimpan sebagian jawabannya sampai semenit bersama jamnya. Hasilnya disimpan bersama `boot_id` milik kernel, jadi masih diketahui saat Rimakata dibuka lagi, dan tidak lagi setelah Disc dimatikan. Selama jamnya belum diketahui, atau zona waktu Disc tidak terbaca, tempatnya kosong. Demi jam itu layar kunci hanya bangun sekali semenit, tepat saat menitnya berganti.
- **Timer tidur:** dihitung dengan jam, suara mengecil dalam 12 detik terakhir, lalu jeda. Volume kembali begitu lagu berhenti. Tidak terbawa ke pembukaan berikutnya, kecuali versi baru yang dibuka oleh pembaruan: timernya diserahkan dan tetap jalan, dengan sisa paling sedikit semenit. Semenit kemudian Disc dimatikan. Tiap tombol atau sentuhan memberi semenit lagi; membuka kunci layar atau memutar lagu membatalkannya. "Sebentar lagi Disc mati" tampil bagi yang menyalakan layar, dan sekali lagi 15 detik sebelum mati. "Akhir lagu ini" menunggu lagu yang tidak berjalan paling lama sepuluh menit. Lagu rusak sesudah timer habis tidak dilewati, supaya musiknya tidak mulai lagi.
- **Mati sendiri** (`watch_use` di `src/ui.c`, `switch_off` di `src/main.c`): player bawaan yang mematikan Disc setelah lama tidak dipakai berhenti selama Rimakata terbuka, jadi Rimakata yang melakukannya, dengan waktu dari setelan Disc. Yang dihitung sebagai dipakai: lagu yang berjalan, tombol, sentuhan (jari yang diam lebih dari semenit tidak), pengisi daya yang terpasang, dan pembacaan koleksi. Semuanya disimpan dan ditutup dulu seperti saat keluar, dengan layar tetap gelap, lalu sistem diminta mematikan Disc (`/sbin/poweroff`). Rimakata menunggu sampai dihentikan sistem; kalau keluar lebih dulu, player bawaan akan muncul dan menerangi kamar. Kalau sistem menolak, player bawaan kembali seperti biasa dan alasannya ada di `jejak-menyala.txt`. Penutupan yang macet dibatasi 90 detik; setelah itu sistem tetap diminta. Batas yang sama berlaku saat keluar biasa dan saat versi baru mengambil alih; di sana player bawaan yang kembali.
- **Baterai:** persennya dibaca tiap 5 detik, hanya saat layar menyala. Keadaan pengisi daya tidak menunggu itu: `port` membangunkan layar begitu ada perubahan. Petir kecil di atas gambar baterai berarti pengisi daya terpasang; isinya hijau selama mengisi, dan putih bila ditahan batas 80% atau suhu. Celah di sekeliling petir memakai warna yang ada di belakangnya, supaya petir terbaca di atas sampul apa pun. Hijau berarti perintah mengisi diterima, bukan bahwa arus pasti mengalir; karena itu peringatan 20% dan 10% tetap muncul kalau persennya turun selagi hijau. Kalau sistem tidak memberi angka, tidak ada yang ditampilkan.
- **Kesehatan baterai** (`src/cell.c`): alat ukur Disc memberi persen dan arus, tidak memberi kapasitas. Jadi arusnya dijumlahkan selama persennya bergerak sedikitnya 20 ke satu arah, dan jumlah itu dibandingkan dengan 1.450 mAh milik baterai baru. Hitungannya diulang bila arah arus berbalik, ada jeda lebih dari semenit, atau persennya melompat lebih jauh daripada yang mungkin dari arus itu. Sebelum cukup, halaman Baterai menulis sudah berapa persen yang terukur, bukan menebak.
- **Memori:** Disc yang kehabisan memori berhenti menanggapi, lalu watchdog-nya memulai ulang seluruh perangkat. Karena itu JPEG dibaca sepotong-sepotong langsung ke ukuran kecil (`src/jpeg.c`, paling banyak 12 MB; sampul 3600 × 3600 butuh sekitar 3 MB). Gambar lain hanya dibuka bila butuh paling banyak 28 MB dan 30 MB masih tersisa untuk sistem. Tidak ada file gambar yang dimuat utuh.
- **Jejak dan mode aman** (`src/guard.c`): setiap langkah langsung dikirim ke `jejak.txt` di kartu oleh utas tersendiri, jadi kartu yang lambat tidak menahan layar. Tanda di folder data dihapus setelah satu menit atau saat ditutup. Bila tanda itu masih ada saat dibuka, jejak lama disimpan sebagai `jejak-restart.txt`, dan Rimakata mulai tanpa memutar lagu, tanpa membaca sampul baru, tanpa filter dan DRE, dan tanpa menyalakan Bluetooth. Dalam menit pertama kunjungan seperti itu, tiap langkah ditunggu sampai benar-benar ada di kartu sebelum langkah berikutnya dimulai. Setelah pembaruan, versi baru meneruskan `jejak.txt` yang sama, jadi langkah versi sebelumnya tetap terbaca.
- **Mengalah pada sistem:** utas suara memakai nice −12, bukan prioritas real-time. Kalau memori tetap habis, kernel diminta menutup Rimakata lebih dulu.
- **Bahasa:** ikuti sistem, bisa diganti di Pengaturan (Indonesia, Inggris, Mandarin sederhana dan tradisional).

## Setelan dari Disc
Rimakata membaca setelan player bawaan supaya tidak ada yang diatur dua kali. **Hanya dibaca, tidak pernah ditulis**; mengubahnya tetap di Disc.

| Diambil dari Disc | Perilaku |
|---|---|
| Balans, filter DAC, DRE, batas volume, fungsi tombol volume, bahasa | Diterapkan saat aplikasi dibuka |
| Equalizer | Kurvanya dihitung ulang di `eq`. Preset bawaan yang kurvanya tidak terbaca memakai kurva Rimakata, bertanda "Mirip". Pilihan di menu Equalizer hanya berlaku di Rimakata. |
| Mati otomatis | Berlaku juga selama Rimakata terbuka. Hanya 1 menit sampai 24 jam yang dipakai; angka lain berarti tidak pernah |
| Jaringan Wi-Fi | Dipakai bersama jaringan yang ditambahkan di Rimakata |
| Favorit | Diambil sekali ke "Disukai"; yang dihapus di sini tidak kembali |
| Playlist | Tampil, tidak bisa diubah |
| Perangkat Bluetooth | Yang sudah dipasangkan langsung dikenal |

Setelan Disc yang belum diikuti: gain, ReplayGain, gapless, lama layar menyala, dan layar kunci. Layar kunci bawaan digambar oleh player bawaan, yang dihentikan firmware selama Rimakata terbuka, jadi yang bisa diambil hanya setelannya. Rimakata sendiri selalu menerapkan ReplayGain bila tag-nya ada, dan selalu menyambung lagu tanpa jeda. Letak datanya berasal dari catatan komunitas: [snowsky-disc-qemu](https://github.com/eudj1n/snowsky-disc-qemu/blob/2.x/emulator/docs/settings.md) dan [diskOS](https://github.com/b0hemia/diskOS/blob/main/docs/RE_CATALOGUE.md). Cara Bluetooth mengikuti [panduan SDK FiiO](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application). Tabel setelan dan Bluetooth sudah terbukti di Disc; favorit, playlist, kurva equalizer, dan jaringan Wi-Fi milik Disc baru diuji dengan tiruan.

## Baterai
| Keadaan | Layar mati setelah |
|---|---|
| Umumnya | Pilihan pengguna, 15 detik sampai 5 menit; awalnya 30 detik |
| Mengetik, USB Audio, cek perangkat, pertanyaan | Sama, tetapi paling cepat 60 detik |
| Lirik berjalan | Pilihan sendiri, 30 detik sampai tidak mati; awalnya 5 menit |
| Kartu Bagikan | Sama, tetapi paling cepat 5 menit |
| Terkunci | Pilihan sendiri, 5 sampai 60 detik; awalnya 8 detik. Sentuhan langsung ditidurkan |

- Layar meredup setelah dua pertiga dari waktu itu, dan di layar lirik paling lambat setelah 20 detik.
- Sentuhan ditidurkan 60 detik setelah layar mati sendiri, atau langsung bila dimatikan dengan tombol daya atau mati selagi terkunci. Bila ada jari di atasnya, ditunggu sampai jari itu diangkat, paling lama 60 detik: yang tidur tidak memberi tahu kapan jarinya pergi, dan kernel lalu menelan sentuhan berikutnya.
- DAC ditidurkan 20 detik setelah jeda, dan tidak dipakai selama Bluetooth.
- Wi-Fi hanya menyala saat mencari lirik. Bluetooth hanya menyala bila dipilih.
- Disc mati sepenuhnya semenit setelah timer tidur habis, dan setelah lama tidak dipakai bila mati otomatis aktif di Disc. Selama diisi tidak.
- Layar hanya digambar ulang bila ada yang berubah.

## Decoder firmware
Dipelajari dari uji di Disc dan catatan [Disc Albums](https://github.com/pipe-code/disc-albums); `tests/fake_decoder.c` menegakkan aturan yang sama.
- Hanya satu lagu dan satu utas. Tiap lagu: init, `GetAudioMediaInfo`, buka, baca, tutup, shutdown.
- `GetAudioMediaInfoSimple` tidak dipakai karena isinya tidak bisa dipakai di Disc. Judul dan durasi dibaca sendiri oleh `tags`; sample rate untuk memutar diambil dari `GetAudioMediaInfo`, dan dari `tags` hanya bila kosong.
- `AudioCodecSeek` memakai milidetik.
- Kalau sebuah lagu gagal, dicoba sekali lagi dari awal, lalu sebabnya ditulis ke `laporan.txt`.

## DSD
Dekoder firmware tidak dipakai untuk DSD: belum diketahui apa yang diberikannya, dan bit DSD yang disangka PCM adalah derau sekeras-kerasnya. Karena itu `.dsf` dan `.dff` tidak pernah sampai ke sana, juga kalau isinya ditolak.
- **Isi file dikenali dari isinya**, bukan dari namanya: `.dsf` dan `.dff`, DSD64 sampai DSD512, keluarga 44,1 dan 48 kHz. Dari file dengan lebih dari dua kanal, dua yang pertama yang diputar. DST ditolak.
- **Dua penyaring FIR:** dari 1 bit ke 352,8 kHz dengan tabel per delapan bit, lalu ke 176,4 kHz 32 bit. Rata dalam 0,02 dB sampai 22 kHz, separuh kerasnya di 47 kHz, dan yang terlipat kembali di bawah −114 dB.
- **Jalur sempit** 44,1 atau 48 kHz, rata sampai 19,5 kHz, untuk Bluetooth dan DAC yang menolak 176,4 kHz. Derau DSD di atas 20 kHz dibuang di sini, supaya pengubah laju milik sistem tidak melipatnya ke dalam musik. Bila keluarannya diganti di tengah lagu (colokan, kabel, atau Bluetooth), lagunya dibuka ulang di tempat yang sama begitu posisinya disiapkan lagi.
- **Kerasnya apa adanya:** 0 dB DSD menjadi −6 dB PCM. Tidak ada kenaikan yang disembunyikan.
- **Lagu yang menyatu:** ujung lagu disaring bersama awal lagu berikutnya (`dsd_follow`), jadi rekaman yang dipotong di tengah musik tersambung tanpa bekas. Pemutar memberitahukannya pada detik terakhir.
- **Lompatan tepat** sampai ke sampelnya, karena letak tiap bit bisa dihitung.

## Susunan kode
| Bagian | File di `src/` |
|---|---|
| Suara | `player` utas pemutar, `decoder` pembungkus libfiio_decoder, `dsd` pembaca DSD, `eq` equalizer dan crossfeed, `audio_out` DAC, PCM, jalur Bluetooth, dan DAC USB |
| Koleksi | `tags` pembaca tag, `library` lagu dan pengelompokan, `lists` disukai dan playlist, `plays` hitungan lagu yang didengar, `queue` antrean, `folders` folder, `search` pencarian, `cover` sampul dan warna, `jpeg` pembaca JPEG hemat memori |
| Lirik | `lrc` pembaca, `lyrics` pencarian, `http` dan `roots` HTTPS |
| Disc | `stock` setelan dan data player bawaan, `wifi` + `wifi.sh`, `bt` + `bt.sh`, `port` USB-C, pengisian, dan baterai, `cell` kapasitas baterai, `power` layar dan sentuhan |
| Tampilan | `ui` semua layar, `splash` logo pembuka, `roll` daftar panjang, `draw` huruf dan bentuk, `icons.h`, `text` terjemahan |
| Pembaruan | `update` daftar rilis, tanda tangan, dan penggantian file; `about` halamannya; `logo` garis tepi dan lambang, dipakai juga oleh `splash` |
| Lainnya | `store` simpanan, `clock` jam dari jawaban server, `report` laporan, `guard` jejak dan mode aman, `util`, `main` perangkat |

Pengujian memakai kode yang sama di PC, dengan pustaka dan program perangkat tiruan di `tests/`.
