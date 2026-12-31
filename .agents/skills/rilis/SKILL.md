---
name: rilis
description: Use when raising the Rimakata version, building the package, committing or pushing to GitHub, or when asked whether a version can go out or whether "Cek pembaruan" may be pressed (rilis, naikkan versi, upload ke github, push).
---

# Menerbitkan versi

Apa pun yang ada di `main` langsung ditawarkan ke setiap Disc yang menekan **Cek pembaruan**, dan versi yang sudah terpasang tidak bisa ditarik. Yang salah hanya bisa diperbaiki dengan versi yang lebih tinggi.

## Izin

Commit dan push hanya bila pemilik proyek memintanya untuk versi ini, misalnya "upload ke github". "Lanjutkan", "bagus", atau izin untuk versi sebelumnya bukan izin. Tanpa izin: nomor versinya tidak dinaikkan. Uji dan laporkan pekerjaannya, lalu tanyakan. Permintaan yang menyebut "rilis" atau nomor versi berikutnya adalah izin untuk langkah 1 sampai 3; push tetap ditanyakan bila tidak disebut.

"Unggah kalau semua sudah lulus" adalah izin bersyarat: langkah 2 harus lulus seluruhnya, tanpa kecuali.

## 1. Nomor dan dokumen

- `VERSION` di Makefile: fitur baru menaikkan angka tengah (1.10.0 → 1.11.0), perbaikan saja menaikkan yang terakhir (1.10.0 → 1.10.1). `BUILD_TIME` ikut dinaikkan; perintahnya ada di atas barisnya.
- Nomor versi juga disebut di `README.md`, `docs/panduan-pasang.md`, `docs/privasi.md`, dan `docs/rancangan.md`: cari yang lama dengan `grep -rn "1\.10\.0" README.md docs/*.md`, dan ganti hanya yang berarti "versi sekarang".
- `assets/yang-baru.txt`: versi baru di paling atas, dalam empat bahasa. Tampil di halaman Yang baru dan ditawarkan kepada yang belum memperbarui; bagian uji `inti` gagal kalau versinya tidak ada di sana.
- `docs/catatan-pengembangan.md`: riwayat versinya di bab 2, **Hasil x.y.z** di bab 4, yang belum terbukti di Disc di bab 6.
- Gambar di `docs/gambar` diperbarui bila halamannya berubah: `python tools/buat_gambar.py build/periksa/gambar` (perlu Pillow; di komputer ini Python milik Windows yang punya).

Perubahan dokumen atau alat uji saja tidak menaikkan versi dan tidak mengubah `dist/`.

## 2. Tinjau dulu, lalu periksa semuanya sekali

Sebelum fitur besar terbit, minta seseorang yang tidak menulisnya membaca perubahannya. Dua kesalahan terberat di 1.10.0 dan dua di 1.11.0 ditemukan begitu, bukan oleh pengujian. Perbaikan atas temuannya juga dibaca lagi: yang terberat di 1.11.0 datang dari perbaikan seperti itu. Kerjakan ini **sebelum** pemeriksaan di bawah: setelah kode berubah lagi, seluruhnya harus diulang.

```sh
bash tools/periksa.sh rilis            # sekitar 10 menit, di latar belakang, tanpa pembangunan lain di sebelahnya
bash tools/periksa.sh ras <bagian>     # bila ada utas atau data bersama yang baru
```

Semua baris ringkasannya harus `lulus`. Yang gagal dicari sebabnya, juga bila putaran berikutnya lulus. Beri laptopnya jeda sekitar lima menit di antara dua putaran: prosesor yang panas melambat sampai kurang dari separuhnya.

## 3. Pastikan isinya

- `git status` dan `git diff --stat`: hanya yang dimaksud. Tidak ada kunci, laporan dari Disc, atau alamat headphone.
- `assets/app.json` tidak berubah.
- `dist/terbaru` dimulai dengan `Rimakata x.y.z`. "TIDAK diperbarui" berarti kuncinya tidak ditemukan: berhenti.

## 4. Commit, periksa, push

1. Satu commit berisi kode, dokumen, dan `dist/`. Sesudahnya `git status` harus bersih: file baru yang lupa di-`git add` tidak ketahuan oleh pengujian, karena filenya ada di folder ini. Bentuk pesannya di [AGENTS.md](../../../AGENTS.md#cara-kerja).
2. `python3 -I tools/cek_rilis.py` (di WSL) memeriksa isi commit, seperti Disc memeriksanya. Gagal: jangan push.
3. Push segera setelahnya.

## 5. Sesudah push

GitHub masih bisa melayani daftar lama sampai 5 menit. Tunggu, lalu:

```sh
bash tools/periksa.sh github
```

`github` juga membandingkan zip di Releases, yang ditaruh `.github/workflows/rilis.yml` dalam satu dua menit. Kalau hanya Releases yang belum ada, pembaruan di Disc tidak terganggu: lihat tab Actions, lalu jalankan lagi dari sana. `bash tools/periksa.sh unduhan` menyebut jumlah unduhannya.

Baru setelah itu lulus, katakan bahwa **Cek pembaruan** boleh ditekan. Sebutkan juga apa yang belum pernah dicoba di Disc sungguhan dan apa yang sebaiknya dicoba pertama.
