# Cara memasang Rimakata di Snowsky Disc

Rimakata adalah pemutar musik dengan lirik berjalan. Aplikasinya disimpan di kartu TF dan firmware Disc tidak diubah.

![Layar koleksi, putar, dan lirik](gambar/layar.png)

> **Versi awal.** Rimakata sudah diuji di simulator, tetapi belum di Disc sungguhan. Cadangkan isi kartu TF dulu, dan mulai mendengarkan dengan volume rendah. Aplikasi pihak ketiga di Disc berjalan dengan akses penuh ke sistem, jadi pasang hanya dari sumber yang kamu percaya.

## Siapkan
- Snowsky Disc dengan firmware terbaru. Pastikan ada menu **Settings → App management**. Kalau belum ada, [perbarui firmware](https://www.fiio.com/newsinfo/1111807.html) dulu.
- Kartu TF berformat FAT32 atau exFAT, berisi lagumu.
- Komputer dan pembaca kartu.

## 1. Salin ke kartu TF
1. Unduh [Rimakata dalam bentuk ZIP](https://github.com/devarify/rimakata/archive/refs/heads/main.zip), lalu ekstrak.
2. Buka folder hasil ekstrak, masuk ke `dist`. Di dalamnya ada folder `apps`.
3. Salin folder `apps` itu ke bagian paling luar kartu TF. Kalau kartu sudah punya folder `apps`, gabungkan saja.
4. Keluarkan kartu dengan aman (*eject*) dari komputer.

Susunannya harus seperti ini:

```text
Kartu TF
├── apps
│   └── rimakata
│       ├── app.json
│       ├── icon.png
│       ├── libdisc_hw.so.1
│       ├── LISENSI.txt
│       ├── rimakata
│       └── wifi.sh
└── (lagu-lagumu)
```

## 2. Pasang di Disc
1. Masukkan kartu TF, lalu nyalakan Disc.
2. Di layar utama, buka **File browser**.
3. Masuk ke `apps`, lalu `rimakata`.
4. Ketuk `app.json`, lalu setujui pemasangan.
5. Kembali ke layar utama, geser sampai terlihat **Rimakata**, lalu ketuk.

Pemasangan cukup sekali. Kartu TF harus tetap terpasang karena aplikasinya ada di sana. Saat pertama dibuka, Rimakata membaca semua lagu di kartu, jadi tunggu sampai koleksinya muncul.

## 3. Sambungkan Wi-Fi untuk lirik
1. Putar lagu, lalu geser ke atas untuk membuka lirik.
2. Ketuk **Sambungkan Wi-Fi**, pilih jaringan, ketik sandinya, lalu ketuk **Sambung**.

![Tidak ada Wi-Fi, pilih Wi-Fi, dan ketik sandi](gambar/wifi.png)

Lirik dicari di LRCLIB dan disimpan di kartu, jadi lagu yang sama tidak perlu Wi-Fi lagi.

**Malas mengetik di layar kecil?** Di komputer, buat file `wifi.txt` di folder `apps/rimakata`. Baris pertama nama Wi-Fi, baris kedua sandinya. Rimakata membacanya saat dibuka, lalu menghapusnya.

**Tidak ada Wi-Fi?** Salin file `.lrc` ke samping lagu dengan nama yang sama, misalnya `Lagu.flac` dan `Lagu.lrc`.

## Tombol yang perlu diingat
| Yang dilakukan | Hasilnya |
|---|---|
| Tekan Vol+ / Vol− | Mengatur volume |
| **Tahan Vol+** / **tahan Vol−** | Lagu sebelumnya / berikutnya |
| Geser kiri / kanan | Lagu berikutnya / sebelumnya |
| Geser ke atas / ke bawah | Buka lirik / kembali |
| Tekan tombol daya | Matikan atau nyalakan layar, musik tetap berjalan |
| **Tahan tombol daya 3 detik** | Keluar ke tampilan bawaan Disc |

Kamu juga bisa keluar lewat **Pengaturan → Keluar**.

## Memperbarui
1. Salin folder `apps/rimakata` yang baru ke kartu, timpa yang lama.
2. Di Disc, ketuk lagi `app.json` dan setujui.

Lirik dan pengaturanmu tetap ada.

## Menghapus
1. Di Disc, buka **Settings → App management**, ketuk **Rimakata**, lalu setujui.
2. Di komputer, hapus folder `apps/rimakata` dari kartu TF.

## Kalau ada masalah
| Masalah | Yang bisa dicoba |
|---|---|
| Ketuk `app.json` tidak terjadi apa-apa | Perbarui firmware. Pastikan semua file ada di `apps/rimakata`, bukan di `apps/rimakata/rimakata` atau langsung di `apps`. |
| Rimakata tidak ada di layar utama | Ulangi langkah 2 dan pastikan pemasangan disetujui. |
| Rimakata tidak mau terbuka | Pastikan kartu TF terpasang. Salin ulang foldernya, lalu pasang lagi. |
| "Belum ada lagu" | Simpan lagu di luar folder `apps`. Format yang didukung: FLAC, MP3, WAV, M4A, AAC, OGG, Opus, APE, WMA, AIFF. |
| "Wi-Fi gagal tersambung" | Periksa sandi dan dekati router. Jaringan khusus WPA3 dan Wi-Fi kantor yang meminta nama pengguna belum didukung. |
| "Lirik tidak ditemukan" | Periksa judul, artis, dan album di tag lagu. Kalau memang belum ada di LRCLIB, pakai file `.lrc`. |
| Lirik terlalu cepat atau lambat | Ketuk **Geser waktu** di layar lirik. |
| Layar tidak menanggapi sentuhan setelah mati | Tekan tombol daya. Layar sentuh ikut tidur untuk menghemat baterai. |
| Aplikasi macet | Tahan tombol daya 3 detik untuk keluar. |

### Melaporkan masalah
1. Buka **Pengaturan → Cek perangkat**.
2. Tekan dan tahan tiap tombol Disc satu per satu.
3. Ketuk **Simpan laporan**.
4. Buat [issue di GitHub](https://github.com/devarify/rimakata/issues), ceritakan masalahnya dan versi firmware-mu, lalu lampirkan `apps/rimakata/laporan.txt` dari kartu TF.

Laporan itu tidak berisi nama Wi-Fi atau sandi.

![Pengaturan dan Cek perangkat](gambar/cek.png)

*Gambar di halaman ini diambil dari simulator.*
