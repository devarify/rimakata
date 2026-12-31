# Panduan kerja Rimakata

Untuk siapa pun, orang atau agen, yang akan mengubah proyek ini. Rimakata adalah pemutar musik dengan lirik berjalan untuk Snowsky Disc: C, LVGL 8.4, layar bulat 360 × 360, prosesor MIPS, memori sisa sekitar 78 MB. **Rilisnya langsung ditawarkan ke Disc milik orang lain, jadi yang sudah berjalan tidak boleh rusak.**

## Cari di mana

| Yang dicari | Tempatnya |
|---|---|
| Fitur X ada di file mana, dan uji mana yang menjaganya | [docs/fitur.md](docs/fitur.md) |
| Apa yang dijanjikan tiap fitur, gerakan, susunan kode | [docs/rancangan.md](docs/rancangan.md) |
| Ukuran, warna, huruf, dan nada tulisan di layar | [DESIGN.md](DESIGN.md) |
| Alasan sebuah keputusan, riwayat versi, perilaku Disc yang tidak tertulis di mana pun | [docs/catatan-pengembangan.md](docs/catatan-pengembangan.md) |
| Semua perintah pemeriksaan | `bash tools/periksa.sh` |

## Langkah kerja

| Pekerjaan | Ikuti |
|---|---|
| Menambah atau mengubah fitur, memperbaiki kesalahan | [tambah-fitur](.agents/skills/tambah-fitur/SKILL.md) |
| Menaikkan versi dan menerbitkannya | [rilis](.agents/skills/rilis/SKILL.md) |
| "Di Disc-nya berhenti, senyap, atau memulai ulang" | [periksa-disc](.agents/skills/periksa-disc/SKILL.md) |

## Yang harus disetujui pemilik proyek dulu

- **Commit dan push.** Kerjakan dan uji sampai selesai, lalu berhenti dan laporkan. Izin untuk satu versi tidak berlaku untuk versi berikutnya.
- Data baru yang keluar dari Disc (yang disebut di **Privasi** di bawah tidak pernah boleh, juga dengan izin), alamat internet baru, atau setelan privasi yang awalnya menyala.
- Perintah ke perangkat keras yang belum pernah dipakai Rimakata.
- Menulis ke kartu TF milik pengguna, dan menghapus apa pun yang bukan buatan sendiri.

## Batas yang tidak boleh dilanggar

**Disc**
- Setelan dan basis data player bawaan hanya dibaca. Jam sistem tidak pernah diubah. Firmware tidak diubah, dan enkripsinya tidak disentuh.
- Perintah menyalakan 5 V ke luar (`0x2000492c`) tidak pernah dikirim. Tidak ada `ioctl` tebakan dan tidak ada `/dev/mem`. `/sys/bus/i2c/devices/2-0022/control/*` tidak pernah dibaca dengan `*`: membacanya saja sudah mengubah keadaan port.
- Layar tidak pernah menunggu kartu, Wi-Fi, atau Bluetooth. Yang bisa lama dikerjakan utas lain.
- Memori habis berarti seluruh Disc memulai ulang. Jangan memuat file utuh yang ukurannya ditentukan pengguna.

**Versi yang sudah beredar**
- Pembaruan dikerjakan oleh program lama. Jadi semua file di `dist/apps/rimakata` harus diterima dan bisa dijalankan 1.6.0, juga `wifi.sh`, `bt.sh`, dan `libdisc_hw.so.1`.
- Program baru dibuka dengan `lanjut <yoffset> <sisa>/<lama>`; bentuk itu tetap dikenali.
- Baris pertama `koleksi` tetap `rimakata-index 4`. Kolom dan baris simpanan hanya ditambah, di belakang; yang lama tidak diganti namanya atau artinya. Pilihan yang disimpan sebagai angka mendapat angka baru di belakang.
- `assets/app.json` tidak berubah: pembaruan tidak mendaftarkannya ulang.
- Versi hanya naik.

**Privasi**
- Yang keluar dari Disc tidak pernah memuat data pribadi: tidak nama pengguna, nama Wi-Fi, sandi, alamat headphone, atau letak file.
- Laporan dari Disc pengguna memuat nama file lagu, dan laporan versi lama juga alamat headphone. Laporan dan jejak tidak disalin ke repositori, commit, atau internet.
- Kunci tanda tangan (`KEY` di Makefile) tidak pernah masuk repositori, log, atau percakapan.

## Cara kerja

- **Uji dulu, baru kode.** Lihat ujinya gagal karena alasan yang benar. Kesalahan yang ditemukan di Disc dijadikan `RULE(...)` di perangkat tiruan (`tests/fake_*.c`) sampai gagalnya sama.
- **Satu kali gagal tetap punya sebab,** juga bila putaran berikutnya lulus. Cari sebabnya, jangan diulang sampai hijau. Uji yang mengukur waktu memang gagal bila laptop memakai baterai (`periksa.sh` menolaknya), komputernya sibuk, atau prosesornya kepanasan sesudah beberapa putaran berat. Tetapi saat lambat itu pula kesalahan sungguhan muncul, karena Disc juga lambat.
- **Uji PC yang lulus belum membuktikan Disc-nya.** Bedakan selalu "lulus di tiruan" dan "terbukti di Disc", juga di dokumen.
- **Kode:** ikuti gaya file di sekitarnya. Nama dan komentar kode berbahasa Inggris, dokumen berbahasa Indonesia, tulisan di layar dalam empat bahasa. Peringatan kompiler dianggap kesalahan. Kompiler SDK lebih tua, jadi `periksa.sh paket` harus ikut lulus.
- **Dokumen ikut berubah bersama kodenya.** Bagian uji dan file baru disebut di [docs/fitur.md](docs/fitur.md); bagian uji `dokumen` gagal kalau lupa.
- **Pesan commit** berbahasa Indonesia: `Rimakata x.y.z: ringkasan`, butir perubahan, lalu apa yang diuji dan apakah sudah dicoba di Disc. Tanpa baris rekan penulis dan tanpa menyebut alat yang membuatnya.

## Lingkungan

Dibangun di Linux atau WSL2. `tools/siapkan.sh` mengisi `~/rimakata-dev` sekali saja (SDK, Mbed TLS, emulator).

```sh
# semua di WSL; dari Windows, di folder proyek, tambahkan di depannya: wsl -d Ubuntu --
bash tools/periksa.sh                                  # daftar perintah
bash tools/periksa.sh cepat layar-tidur 'layar-besar*' # bangun, lalu jalankan bagian itu saja
```

- Hasilnya ada di `build/periksa` dan tidak ikut Git: gambar layar di `gambar`, catatan lengkap bagian yang gagal di `gagal`.
- `semua`, `mips-layar`, dan `rilis` lebih lama dari dua menit: jalankan di latar belakang, satu pada satu waktu, tanpa pembangunan lain di sebelahnya.
- Setelah mengembalikan file ke isi lama, `touch` file itu. `make` menilai dari waktunya, jadi tanpa itu objek dari percobaan tadi tetap dipakai.
- `sim.c` dan `ui.c` panjang barisnya. Cari dengan `grep -n "^static void part_nama"`, jangan dibaca dari atas.
