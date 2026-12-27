# Rimakata: rancangan

Pemutar musik dengan lirik berjalan untuk Snowsky Disc (dual CS43131), dipasang dari kartu TF.

**Tujuan:** dari "ingin dengar" ke "sudah terputar" secepat mungkin, dengan lirik yang pas dan pemakaian yang nyaman.
**Bukan tujuan versi 1:** streaming, equalizer, Bluetooth, DSD.
**Batas:** firmware tidak diubah. Saat aplikasi dibuka, firmware menghentikan player bawaan, dan memulihkannya saat aplikasi ditutup.

## Pendekatan
| Pilihan | Hasil |
|---|---|
| **C + LVGL dari SDK (dipilih)** | Ringan, gaya sama dengan contoh resmi, memakai decoder firmware |
| Mengendalikan player bawaan | Ditolak: belum ada antarmukanya, perlu mengubah firmware |
| Decoder sendiri | Ditolak: menggandakan yang sudah ada di firmware |

## Aturan perilaku
- **Lirik**, urutan sumber: pilihan pengguna, `.lrc` di samping lagu, lirik di dalam file, lalu LRCLIB lewat Wi-Fi. Judul, artis, dan durasi (selisih maks. 2 detik) harus cocok. Hasil unduhan disimpan sebagai `.lrc` di samping lagu dan tidak pernah menimpa file yang ada.
- **Tanpa Wi-Fi:** tawarkan sambung Wi-Fi (utama) atau buka file `.lrc`.
- **Sinkron:** satu posisi untuk waktu, garis tepi, dan lirik, dihitung dari audio yang benar-benar sudah keluar dari DAC.
- **Buka/tutup:** lagu, posisi, dan geseran lirik disimpan; data rusak diabaikan.
- **Previous/next:** tahan tombol volume, tombol layar Putar, atau geser. Vol+ = sebelumnya, Vol- = berikutnya.
- **Baterai:** redup 15 dtk, mati 25 dtk; Lirik redup 20 dtk, mati 5 mnt; jeda 8/15 dtk. Sentuhan ditidurkan 60 dtk setelah layar mati otomatis. DAC ditidurkan 20 dtk setelah jeda. Wi-Fi hanya menyala saat mencari lirik.
- **Bahasa:** ikuti sistem bila terbaca, bisa diganti di Pengaturan (Indonesia, Inggris, Mandarin sederhana dan tradisional).

## Susunan kode
`lrc` pembaca lirik; `decoder` pembungkus libfiio_decoder; `library` daftar lagu; `player` utas pemutar; `audio_out` DAC dan PCM; `store` simpanan; `lyrics`+`http` pencarian lirik; `wifi` + `wifi.sh`; `cover` gambar dan warna; `ui` layar; `main` perangkat.
Pengujian memakai kode yang sama di PC, dengan pustaka perangkat tiruan (`tests/fake_*`).
