# Rimakata: rancangan

Pemutar musik lengkap dengan lirik berjalan untuk Snowsky Disc (dual CS43131), dipasang dari kartu TF. Dokumen ini menjelaskan versi 1.1.5. Alasan dan riwayatnya ada di [catatan pengembangan](catatan-pengembangan.md).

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
| Beranda | Enam petak: Disukai, Playlist, Album, Artis, Genre, Lagu. Pengaturan dan status baterai di atas. |
| Daftar | Album, artis, genre, dan playlist. Daftar panjang bisa digulir cepat per huruf di tepi kanan. |
| Isi daftar | Sampul, tombol putar dan acak, lalu lagunya. Titik tiga atau tekan lama membuka menu lagu. |
| Putar | Sampul memenuhi layar, judul, garis waktu, putar/jeda, sebelumnya, berikutnya, acak, ulangi, suka, menu, lirik, antrean. Baris status di puncak: baterai, dan timer tidur bila terpasang. |
| Lirik | Baris yang dinyanyikan berwarna putih dan berada di tengah. Ketuk sebuah baris untuk pindah ke sana. |
| Antrean | Urutan lagu berikutnya |
| Info lagu | Judulnya resolusi (FLAC 24/96), lalu bitrate, sample rate, bit depth, kanal, kompresi, durasi, ukuran, keluaran, dan apa yang diubah pada suara |
| Bagikan | Satu menu, tiga kartu tanpa tombol untuk difoto: album, info lagu, dan lirik. Geser ke samping untuk berpindah; dari layar lirik, kartu lirik tampil dulu. Kartu lirik mencari liriknya sendiri bila belum ada. Bila dibuka untuk lagu yang sedang diputar, kartunya ikut berganti dengan lagu; kartu lagu lain tetap. Layar terang 3 menit; ketuk untuk kembali. |
| Timer tidur | 15, 30, 45, 60, 90 menit, atau akhir lagu |
| Warna menu | Delapan warna melingkar mengikuti layar bulat, dengan contoh di tengah |
| Pengaturan | Bluetooth, USB Audio, equalizer, Wi-Fi, Setelan dari Disc, jaga telinga, warna menu, bahasa, cek perangkat, keluar |

Bilah kecil di bawah layar koleksi menunjukkan lagu yang sedang diputar. Baris daftar menyempit mengikuti tepi bulat, sehingga tidak ada teks yang terpotong. Di baris yang sempit, judul didahulukan dan keterangan kanan disembunyikan.

## Gerakan dan tombol
| Gerakan | Layar putar | Layar lirik | Layar lain |
|---|---|---|---|
| Geser kiri / kanan | Lagu berikutnya / sebelumnya | Sama | Buka layar putar (dari koleksi) / kembali |
| Geser atas | Buka lirik | Menggulir | Menggulir |
| Geser bawah | Kembali | Menggulir; kembali bila belum ada lirik | Menggulir |

- **Geser ke kanan dari tepi kiri** (56 piksel dari tepi bulat): kembali di semua layar, seperti player bawaan. Papan ketik dikecualikan supaya ketikan yang tergeser tidak menutupnya. Panah di atas tetap ada.
- **"Sebelumnya"** pada tombol layar: setelah 3 detik, lagu kembali ke awal dulu.
- **Garis waktu:** menarik jari jauh dari garis membatalkannya. Usapan naik atau turun yang dimulai di garis tetap dianggap usapan.
- **Tombol volume:** sekali, dua kali, dan tahan mengikuti pilihan di Settings Disc. Bila dipakai mengganti lagu, Vol+ = sebelumnya dan Vol− = berikutnya.
- **Tombol daya:** layar mati atau menyala, musik tetap berjalan. Ditahan 3 detik: keluar.

## Warna dan huruf
Koleksi memakai dasar hitam, huruf putih, dan satu aksen pilihan pengguna: Koral `#FF86A5` (awal), Jingga, Madu, Limau, Mint, Langit, Lavender, atau Perak. Warna petak dan abu-abunya dihitung dari aksen itu (`draw_theme`). Layar putar mengambil warna dari sampul. Layar lirik memakai warna sampul yang lebih pekat sebagai latar, dengan kontras yang tetap terjaga. Hurufnya Red Hat Display, ikonnya Material Icons Round, dan aksara Asia memakai huruf milik firmware.

## Aturan perilaku
- **Lirik**, urutan sumber: pilihan pengguna, `.lrc` di samping lagu, lirik di dalam file, lalu LRCLIB lewat Wi-Fi. Judul, artis, dan durasi (selisih maks. 2 detik) harus cocok. Hasil unduhan disimpan sebagai `.lrc` di samping lagu dan tidak pernah menimpa file yang ada.
- **Tanpa Wi-Fi:** tawarkan sambung Wi-Fi (utama) atau buka file `.lrc`.
- **Sinkron:** satu posisi untuk waktu, garis waktu, dan lirik, dihitung dari suara yang benar-benar sudah keluar. Bila pengguna menggulir lirik, layar menunggu 3 detik sebelum kembali ke baris yang dinyanyikan.
- **Pengatur waktu lirik:** langkah 0,5 detik sampai ±10 detik, disimpan per lagu. Hanya kata-katanya yang bergeser; suara tidak pernah disentuh.
- **Buka/tutup:** lagu, posisi, antrean, layar, dan perangkat Bluetooth terakhir dipulihkan. Data rusak diabaikan.
- **Suara:** setiap berhenti atau pindah posisi, PCM ditutup dan disiapkan dari awal. PCM yang sudah dihentikan tidak boleh dipakai lagi.
- **Bluetooth putus atau kabel DAC dicabut:** lagu dijeda, tidak dilanjutkan lewat colokan.
- **USB Audio** (`src/port.c`): Rimakata tidak pernah menyalakan daya 5 V ke luar dan tidak mengubah arah port. Bila Disc sudah di mode USB Audio, portnya dibiarkan, lalu kartu suara `USB-Audio` dipakai begitu muncul. Volume awal 25; di 100 tanpa equalizer dan ReplayGain, setiap bit sama dengan isi file.
- **Mengisi baterai:** `power_manage: "n"` membuat aplikasi bertanggung jawab atas pengisian. Di mode selain USB Audio, Rimakata mengirim perintah yang sama dengan pengawas firmware, termasuk batas 80%. Kalau Disc masih memakai pendaftaran lama (`"y"`), Rimakata tidak menyentuhnya.
- **Jaga telinga:** volume DAC tidak terlihat dari Disc, jadi volume USB di atas 40 (−36 dB) harus disetujui sekali tiap sambungan. Sebelum dijawab, volume ditahan di 40; mundur berarti tidak, dan layar mati menunda pertanyaannya. Volume USB berjarak 0,6 dB per angka, naik paling cepat 15 dB per detik, turun seketika. Pengingat istirahat setelah 60 menit; jeda 5 menit mengulang hitungan.
- **Timer tidur:** dihitung dengan jam, suara mengecil dalam 12 detik terakhir, lalu jeda. Volume kembali begitu lagu berhenti. Tidak terbawa ke pembukaan berikutnya.
- **Baterai:** dibaca tiap 5 detik hanya saat layar menyala. Kalau sistem tidak memberi angka, tidak ada yang ditampilkan.
- **Memori:** Disc yang kehabisan memori berhenti menanggapi, lalu watchdog-nya memulai ulang seluruh perangkat. Karena itu JPEG dibaca sepotong-sepotong langsung ke ukuran kecil (`src/jpeg.c`, paling banyak sekitar 5 MB). Gambar lain hanya dibuka bila butuh paling banyak 28 MB dan 30 MB masih tersisa untuk sistem. Tidak ada file gambar yang dimuat utuh.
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

Belum diterapkan: gain, ReplayGain, gapless, dan lama layar menyala. Letak datanya berasal dari catatan komunitas: [snowsky-disc-qemu](https://github.com/eudj1n/snowsky-disc-qemu/blob/2.x/emulator/docs/settings.md) dan [diskOS](https://github.com/b0hemia/diskOS/blob/main/docs/RE_CATALOGUE.md). Cara Bluetooth mengikuti [panduan SDK FiiO](https://github.com/GoldMinerFangFish/snowsky_disc_third_party_application). Semua ini baru diuji dengan tiruan.

## Baterai
| Keadaan | Redup | Mati |
|---|---|---|
| Jeda | 8 detik | 15 detik |
| Memutar | 15 detik | 25 detik |
| Lirik berjalan | 20 detik | 5 menit |

- Sentuhan ditidurkan 60 detik setelah layar mati sendiri, atau langsung bila dimatikan dengan tombol daya.
- DAC ditidurkan 20 detik setelah jeda, dan tidak dipakai selama Bluetooth.
- Wi-Fi hanya menyala saat mencari lirik. Bluetooth hanya menyala bila dipilih.
- Layar hanya digambar ulang bila ada yang berubah.

## Decoder firmware
Dipelajari dari uji di Disc dan catatan [Disc Albums](https://github.com/pipe-code/disc-albums); `tests/fake_decoder.c` menegakkan aturan yang sama.
- Hanya satu lagu dan satu utas. Tiap lagu: init, `GetAudioMediaInfo`, buka, baca, tutup, shutdown.
- `GetAudioMediaInfoSimple` tidak dipakai karena isinya tidak bisa dipakai di Disc. Judul, durasi, dan sample rate dibaca sendiri oleh `tags`.
- `AudioCodecSeek` memakai milidetik.
- Kalau sebuah lagu gagal, dicoba sekali lagi dari awal, lalu sebabnya ditulis ke `laporan.txt`.

## Susunan kode
| Bagian | File di `src/` |
|---|---|
| Suara | `player` utas pemutar, `decoder` pembungkus libfiio_decoder, `eq` equalizer, `audio_out` DAC, PCM, jalur Bluetooth, dan DAC USB |
| Koleksi | `tags` pembaca tag, `library` lagu dan pengelompokan, `lists` disukai dan playlist, `queue` antrean, `cover` sampul dan warna, `jpeg` pembaca JPEG hemat memori |
| Lirik | `lrc` pembaca, `lyrics` pencarian, `http` dan `roots` HTTPS |
| Disc | `stock` setelan dan data player bawaan, `wifi` + `wifi.sh`, `bt` + `bt.sh`, `port` USB-C, pengisian, dan baterai, `power` layar dan sentuhan |
| Tampilan | `ui` semua layar, `roll` daftar panjang, `draw` huruf dan bentuk, `icons.h`, `text` terjemahan |
| Lainnya | `store` simpanan, `report` laporan, `guard` jejak dan mode aman, `util`, `main` perangkat |

Pengujian memakai kode yang sama di PC, dengan pustaka dan program perangkat tiruan di `tests/`.
