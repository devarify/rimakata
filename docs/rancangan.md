# Rimakata: rancangan

Pemutar musik lengkap dengan lirik berjalan untuk Snowsky Disc (dual CS43131), dipasang dari kartu TF. Dokumen ini menjelaskan versi 1.2.1. Alasan dan riwayatnya ada di [catatan pengembangan](catatan-pengembangan.md).

**Tujuan:** dari "ingin dengar" ke "sudah terputar" secepat mungkin, dengan lirik yang pas.
**Bukan tujuan:** streaming, DSD, dan mengubah setelan Disc.
**Batas:** firmware tidak diubah. Saat aplikasi dibuka, firmware menghentikan player bawaan, dan memulihkannya saat aplikasi ditutup. Karena itu menerima Bluetooth, AirPlay, dan USB DAC tidak mungkin dari dalam aplikasi.

## Pendekatan
| Pilihan | Hasil |
|---|---|
| **C + LVGL dari SDK (dipilih)** | Ringan, gaya sama dengan contoh resmi, memakai decoder firmware |
| Mengendalikan player bawaan | Ditolak: belum ada antarmukanya, perlu mengubah firmware |
| Decoder sendiri | Ditolak: menggandakan yang sudah ada di firmware |

## Layar
| Layar | Isi |
|---|---|
| Beranda | Enam petak: Disukai, Playlist, Album, Artis, Genre, Lagu. Pencarian, pengaturan, dan status baterai di atas. |
| Cari | Papan ketik. Jumlah lagu yang cocok terlihat sejak huruf pertama. Kembali dari hasilnya membawa ke ketikan semula. |
| Daftar | Album, artis, genre, dan playlist. Album, artis, dan semua lagu bisa digulir cepat per huruf di tepi kanan bila isinya lebih dari 24. |
| Isi daftar | Sampul, tombol putar dan acak, lalu lagunya. Titik tiga atau tekan lama membuka menu lagu. |
| Putar | Sampul memenuhi layar, judul, garis waktu, putar/jeda, sebelumnya, berikutnya, acak, ulangi, suka, menu, lirik, antrean. Baris status di puncak: baterai, dan timer tidur bila terpasang. |
| Lirik | Baris yang dinyanyikan berwarna putih dan berada di tengah. Ketuk sebuah baris untuk pindah ke sana. |
| Antrean | Urutan lagu berikutnya. "Lalu lagu sejenis" di bawah judulnya berarti Lanjut otomatis menyala. |
| Info lagu | Judulnya resolusi (FLAC 24/96), lalu bitrate, sample rate, bit depth, kanal, kompresi, durasi, ukuran, keluaran, dan apa yang diubah pada suara |
| Bagikan | Satu menu, tiga kartu tanpa tombol untuk difoto: album, info lagu, dan lirik. Geser ke samping untuk berpindah; dari layar lirik, kartu lirik tampil dulu. Kartu lirik mencari liriknya sendiri bila belum ada. Bila dibuka untuk lagu yang sedang diputar, kartunya ikut berganti dengan lagu; kartu lagu lain tetap. Layar terang 3 menit; ketuk untuk kembali. |
| Timer tidur | 15, 30, 45, 60, 90 menit, atau akhir lagu |
| Warna menu | Delapan warna melingkar mengikuti layar bulat, dengan contoh di tengah |
| Pengaturan | Bluetooth, USB Audio, isi baterai (hanya di mode USB Audio tanpa DAC), equalizer, Wi-Fi, Setelan dari Disc, jaga telinga, lanjut otomatis, warna menu, bahasa, kunci layar, privasi, cek perangkat, keluar |

Bilah kecil di bawah layar koleksi menunjukkan lagu yang sedang diputar. Baris daftar menyempit mengikuti tepi bulat, sehingga tidak ada teks yang terpotong. Di baris yang sempit, judul didahulukan dan keterangan kanan disembunyikan.

## Gerakan dan tombol
| Gerakan | Layar putar | Layar lirik | Layar lain |
|---|---|---|---|
| Geser kiri / kanan | Lagu berikutnya / sebelumnya | Sama | Buka layar putar (dari koleksi) / kembali |
| Geser atas | Buka lirik | Menggulir | Menggulir |
| Geser bawah | Kembali | Menggulir; kembali bila belum ada lirik | Menggulir |

- **Geser ke kanan dari tepi kiri** (56 piksel dari tepi bulat): kembali di semua layar, seperti player bawaan. Papan ketik dikecualikan supaya ketikan yang tergeser tidak menutupnya. Panah di atas tetap ada.
- **"Sebelumnya"** pada tombol layar: setelah 3 detik, lagu kembali ke awal dulu. Lagu pertama selalu kembali ke awalnya sendiri, kecuali Ulangi semua menyala.
- **Garis waktu:** menarik jari jauh dari garis membatalkannya. Usapan naik atau turun yang dimulai di garis tetap dianggap usapan, begitu juga usapan cepat ke samping (kurang dari 250 ms).
- **Layar redup:** sentuhan pertama menerangkan layar. Tombol tetap bekerja, tetapi garis waktu dan baris lirik tidak, supaya lagu tidak meloncat hanya karena layarnya ingin dilihat.
- **Tombol volume:** sekali, dua kali, dan tahan mengikuti pilihan di Settings Disc. Bila dipakai mengganti lagu, Vol+ = sebelumnya dan Vol− = berikutnya.
- **Tombol daya:** layar mati atau menyala, musik tetap berjalan. Ditahan 3 detik: keluar.
- **Kunci layar:** sentuhan yang membangunkan layar hanya menampilkan sampul, judul, dan gembok. Tidak ada yang bisa ditekan; geser ke atas (80 piksel, dua kali lebih tegak daripada mendatar) membukanya. Gesekan kain tidak memperpanjang nyala layar: setelah 8 detik layar dan panel sentuhnya tidur, dan hanya tombol daya yang membangunkannya. Tombol daya selalu langsung membuka, karena menekannya disengaja.

## Warna dan huruf
Koleksi memakai dasar hitam, huruf putih, dan satu aksen pilihan pengguna: Koral `#FF86A5` (awal), Jingga, Madu, Limau, Mint, Langit, Lavender, atau Perak. Warna petak dan abu-abunya dihitung dari aksen itu (`draw_theme`). Layar putar mengambil warna dari sampul. Layar lirik memakai warna sampul yang lebih pekat sebagai latar, dengan kontras yang tetap terjaga. Hurufnya Red Hat Display, ikonnya Material Icons Round, dan aksara Asia memakai huruf milik firmware.

## Aturan perilaku
- **Lirik**, urutan sumber: pilihan pengguna, `.lrc` di samping lagu, lirik di dalam file, lalu LRCLIB lewat Wi-Fi. Judul, artis, dan durasi (selisih kurang dari 3 detik) harus cocok. Hasil unduhan disimpan sebagai `.lrc` di samping lagu dan tidak pernah menimpa file yang ada.
- **Tanpa Wi-Fi:** tawarkan sambung Wi-Fi (utama) atau buka file `.lrc`.
- **Sinkron:** satu posisi untuk waktu, garis waktu, dan lirik, dihitung dari suara yang benar-benar sudah keluar. Bila pengguna menggulir lirik, layar menunggu 3 detik sebelum kembali ke baris yang dinyanyikan.
- **Pengatur waktu lirik:** langkah 0,5 detik sampai ±10 detik, disimpan per lagu. Lewat Bluetooth ada geseran kedua per headphone, dengan langkah 0,1 detik, yang dijumlahkan dengan geseran lagunya. Hanya kata-katanya yang bergeser; suara tidak pernah disentuh.
- **Buka/tutup:** lagu, posisi, layar, dan perangkat Bluetooth terakhir dipulihkan. Antrean disusun ulang dari sumbernya. Data rusak diabaikan.
- **Suara:** setiap berhenti atau pindah posisi, PCM ditutup dan disiapkan dari awal. PCM yang sudah dihentikan tidak boleh dipakai lagi.
- **Tanpa jeda:** antarmuka memberi tahu pemutar lagu berikutnya. Begitu lagu habis dibaca, suaranya masih menunggu di penyangga (500 ms; lewat Bluetooth 200 ms; lewat USB pada sample rate tinggi 80 sampai 200 ms); pada saat itu decoder ditutup dan dibuka untuk lagu berikutnya. PCM tidak pernah berhenti. Judul dan lirik baru berganti saat lagu barunya benar-benar terdengar. Bila sample rate berbeda atau filenya gagal dibuka, lagu selesai seperti biasa.
- **Lanjut otomatis:** 20 detik sebelum lagu terakhir habis, sampai 20 lagu ditambahkan ke antrean: paling banyak 10 dari artis yang sama, sisanya dari genre yang sama, atau sembarang bila keduanya tidak ada. Lagu yang sudah ada di antrean tidak diulang. Tidak berlaku saat Ulangi aktif atau timer "akhir lagu ini" terpasang.
- **Pencarian** (`src/search.c`): semua kata harus ada di judul, artis, atau album. Awal kata didahulukan, lalu judul sebelum artis sebelum album. Aksen, tanda baca, dan spasi diabaikan.
- **Mengetuk lagu yang sedang diputar atau dijeda** melanjutkannya dari tempatnya. Kalau diketuk di daftar lain, daftar itu yang menjadi antreannya.
- **Bluetooth putus atau kabel DAC dicabut:** lagu dijeda, tidak dilanjutkan lewat colokan. Pemberitahuan yang datang saat layar mati ditampilkan begitu layar menyala.
- **Menyambung ulang Bluetooth** (`src/bt.c`): tiap 3 detik daftar sambungan ditanyakan langsung ke kernel, tanpa menjalankan program lain. Kalau headphone hilang dua kali berturut-turut, sambungannya dianggap putus, lalu dicoba lagi tujuh kali dengan jeda dari 3 detik sampai semenit. Setelah itu Rimakata tidak lagi memanggil, tetapi tetap menerima headphone yang menyambung sendiri. Lagu tetap dijeda sampai pengguna menekan putar. Memutus dari halaman Bluetooth menghentikan semuanya.
- **Gangguan suara Bluetooth** tidak memutus headphone: aliran yang kehabisan data disiapkan ulang, dan kalau jalurnya hilang, jalur itu diminta lagi pada sambungan yang sama.
- **Dibuka dengan headphone Bluetooth terakhir:** lagu menunggu sampai headphone tersambung, atau berlanjut lewat colokan bila percobaan pertama gagal.
- **Privasi:** gabungan jaringan Wi-Fi hanya ditulis ke RAM. Lirik online dan Wi-Fi dari Disc bisa dimatikan. Rinciannya di [privasi](privasi.md).
- **USB Audio** (`src/port.c`): Rimakata tidak pernah menyalakan daya 5 V ke luar dan tidak mengubah arah port sendiri. Bila Disc sudah di mode USB Audio, portnya dibiarkan, lalu kartu suara `USB-Audio` dipakai begitu muncul. Volume awal 25; di 100 tanpa equalizer, ReplayGain, dan balance, setiap bit sama dengan isi file.
- **Mengisi baterai:** `power_manage: "n"` membuat aplikasi bertanggung jawab atas pengisian. Di mode selain USB Audio, Rimakata mengirim perintah yang sama dengan pengawas firmware, termasuk batas 80%. Seperti di layar pengisian firmware, baterai hanya diisi pada 0 sampai 55 °C. Di mode USB Audio port memberi daya, jadi tidak ada yang diisi. Arahnya hanya dibalik bila pengguna memilih **Isi baterai** dan menyetujui pertanyaannya, dengan dua perintah yang juga dipakai pengawas firmware; membaliknya kembali diserahkan ke player bawaan, karena perintahnya tidak diketahui. Colokan baru diperiksa sedetik setelah dibuka, karena sesaat setelah dibalik masih ada sisa 5 V dari Disc sendiri. Kalau Disc masih memakai pendaftaran lama (`"y"`), Rimakata tidak menyentuhnya.
- **Volume:** tombol memunculkan papan kecil yang tidak bisa digeser, supaya tidak terpencet. Ketukan di papan itu, atau `•••` → Volume, membuka halaman dengan penggeser. Volume mengikuti jarak geser jari, bukan tempat yang disentuh, jadi ketukan tak sengaja tidak pernah mengeraskan suara. Batas volume Disc dan batas 40 untuk USB tetap berlaku.
- **Jaga telinga:** volume DAC tidak terlihat dari Disc, jadi volume USB di atas 40 (−36 dB) harus disetujui sekali tiap sambungan. Sebelum dijawab, volume ditahan di 40; mundur berarti tidak, dan layar mati menunda pertanyaannya. Volume USB berjarak 0,6 dB per angka, naik paling cepat 15 dB per detik, turun seketika. Pengingat istirahat setelah 60 menit; jeda 5 menit mengulang hitungan.
- **Timer tidur:** dihitung dengan jam, suara mengecil dalam 12 detik terakhir, lalu jeda. Volume kembali begitu lagu berhenti. Tidak terbawa ke pembukaan berikutnya.
- **Baterai:** persennya dibaca tiap 5 detik, hanya saat layar menyala. Keadaan pengisi daya tidak menunggu itu: `port` membangunkan layar begitu ada perubahan. Petir kecil di atas gambar baterai berarti pengisi daya terpasang; isinya hijau selama mengisi, dan putih bila ditahan batas 80% atau suhu. Celah di sekeliling petir memakai warna yang ada di belakangnya, supaya petir terbaca di atas sampul apa pun. Hijau berarti perintah mengisi diterima, bukan bahwa arus pasti mengalir; karena itu peringatan 20% dan 10% tetap muncul kalau persennya turun selagi hijau. Kalau sistem tidak memberi angka, tidak ada yang ditampilkan.
- **Memori:** Disc yang kehabisan memori berhenti menanggapi, lalu watchdog-nya memulai ulang seluruh perangkat. Karena itu JPEG dibaca sepotong-sepotong langsung ke ukuran kecil (`src/jpeg.c`, paling banyak 12 MB; sampul 3600 × 3600 butuh sekitar 3 MB). Gambar lain hanya dibuka bila butuh paling banyak 28 MB dan 30 MB masih tersisa untuk sistem. Tidak ada file gambar yang dimuat utuh.
- **Jejak dan mode aman** (`src/guard.c`): langkah pembukaan ditulis langsung ke kartu di `jejak.txt`. Tanda di folder data dihapus setelah satu menit atau saat ditutup. Bila tanda itu masih ada saat dibuka, jejak lama disimpan sebagai `jejak-restart.txt`, dan Rimakata mulai tanpa memutar lagu, tanpa membaca sampul baru, tanpa filter dan DRE, dan tanpa menyalakan Bluetooth.
- **Mengalah pada sistem:** utas suara memakai nice −12, bukan prioritas real-time. Kalau memori tetap habis, kernel diminta menutup Rimakata lebih dulu.
- **Bahasa:** ikuti sistem, bisa diganti di Pengaturan (Indonesia, Inggris, Mandarin sederhana dan tradisional).

## Setelan dari Disc
Rimakata membaca setelan player bawaan supaya tidak ada yang diatur dua kali. **Hanya dibaca, tidak pernah ditulis**; mengubahnya tetap di Disc.

| Diambil dari Disc | Perilaku |
|---|---|
| Balans, filter DAC, DRE, batas volume, fungsi tombol volume, bahasa | Diterapkan saat aplikasi dibuka |
| Equalizer | Kurvanya dihitung ulang di `eq`. Preset bawaan yang kurvanya tidak terbaca memakai kurva Rimakata, bertanda "Mirip". Pilihan di menu Equalizer hanya berlaku di Rimakata. |
| Jaringan Wi-Fi | Dipakai bersama jaringan yang ditambahkan di Rimakata |
| Favorit | Diambil sekali ke "Disukai"; yang dihapus di sini tidak kembali |
| Playlist | Tampil, tidak bisa diubah |
| Perangkat Bluetooth | Yang sudah dipasangkan langsung dikenal |

Setelan Disc yang belum diikuti: gain, ReplayGain, gapless, lama layar menyala, layar kunci, dan mati otomatis. Layar kunci bawaan digambar oleh player bawaan, yang dihentikan firmware selama Rimakata terbuka, jadi yang bisa diambil hanya setelannya. Rimakata sendiri selalu menerapkan ReplayGain bila tag-nya ada, dan selalu menyambung lagu tanpa jeda. Letak datanya berasal dari catatan komunitas: [snowsky-disc-qemu](https://github.com/eudj1n/snowsky-disc-qemu/blob/2.x/emulator/docs/settings.md) dan [diskOS](https://github.com/b0hemia/diskOS/blob/main/docs/RE_CATALOGUE.md). Cara Bluetooth mengikuti [panduan SDK FiiO](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application). Tabel setelan dan Bluetooth sudah terbukti di Disc; favorit, playlist, kurva equalizer, dan jaringan Wi-Fi milik Disc baru diuji dengan tiruan.

## Baterai
| Keadaan | Redup | Mati |
|---|---|---|
| Jeda | 8 detik | 15 detik |
| Memutar | 15 detik | 25 detik |
| Mengetik, USB Audio, cek perangkat, pertanyaan | 30 detik | 60 detik |
| Lirik berjalan | 20 detik | 5 menit |
| Terkunci | 5 detik | 8 detik, sentuhan langsung ditidurkan |

- Sentuhan ditidurkan 60 detik setelah layar mati sendiri, atau langsung bila dimatikan dengan tombol daya.
- DAC ditidurkan 20 detik setelah jeda, dan tidak dipakai selama Bluetooth.
- Wi-Fi hanya menyala saat mencari lirik. Bluetooth hanya menyala bila dipilih.
- Layar hanya digambar ulang bila ada yang berubah.

## Decoder firmware
Dipelajari dari uji di Disc dan catatan [Disc Albums](https://github.com/pipe-code/disc-albums); `tests/fake_decoder.c` menegakkan aturan yang sama.
- Hanya satu lagu dan satu utas. Tiap lagu: init, `GetAudioMediaInfo`, buka, baca, tutup, shutdown.
- `GetAudioMediaInfoSimple` tidak dipakai karena isinya tidak bisa dipakai di Disc. Judul dan durasi dibaca sendiri oleh `tags`; sample rate untuk memutar diambil dari `GetAudioMediaInfo`, dan dari `tags` hanya bila kosong.
- `AudioCodecSeek` memakai milidetik.
- Kalau sebuah lagu gagal, dicoba sekali lagi dari awal, lalu sebabnya ditulis ke `laporan.txt`.

## Susunan kode
| Bagian | File di `src/` |
|---|---|
| Suara | `player` utas pemutar, `decoder` pembungkus libfiio_decoder, `eq` equalizer, `audio_out` DAC, PCM, jalur Bluetooth, dan DAC USB |
| Koleksi | `tags` pembaca tag, `library` lagu dan pengelompokan, `lists` disukai dan playlist, `queue` antrean, `search` pencarian, `cover` sampul dan warna, `jpeg` pembaca JPEG hemat memori |
| Lirik | `lrc` pembaca, `lyrics` pencarian, `http` dan `roots` HTTPS |
| Disc | `stock` setelan dan data player bawaan, `wifi` + `wifi.sh`, `bt` + `bt.sh`, `port` USB-C, pengisian, dan baterai, `power` layar dan sentuhan |
| Tampilan | `ui` semua layar, `roll` daftar panjang, `draw` huruf dan bentuk, `icons.h`, `text` terjemahan |
| Lainnya | `store` simpanan, `report` laporan, `guard` jejak dan mode aman, `util`, `main` perangkat |

Pengujian memakai kode yang sama di PC, dengan pustaka dan program perangkat tiruan di `tests/`.
