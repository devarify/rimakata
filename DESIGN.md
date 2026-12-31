# Aturan tampilan Rimakata

Untuk siapa pun yang menambah atau mengubah halaman. Isinya ukuran dan kebiasaan yang membuat halaman baru terasa seperti bagian dari aplikasi yang sama. Daftar halaman dan gerakannya ada di [rancangan](docs/rancangan.md#layar); gambar hampir semuanya ada di [docs/gambar](docs/gambar/).

**Ukurannya satu:** orang bisa memakainya sambil berjalan, dengan satu ibu jari, tanpa membaca petunjuk. Kalau pilihannya indah atau nyaman, pilih nyaman.

## Layar bulat

- Kanvasnya 360 × 360 dengan pusat (180, 180), dan sudutnya tidak terlihat. Pada ketinggian `y`, lebar yang tampak adalah `2·√(180² − (y − 180)²)`: 211 piksel di y = 34, 306 di y = 85, dan 360 di tengah.
- Judul di tengah, dekat puncak. Isi terlebar di tengah layar. Yang di puncak dan di dasar harus pendek.
- Daftar memakai `roll`: barisnya sudah menyempit mengikuti tepi. Jangan menyusun daftar dengan tangan.
- Garis status (baterai, timer, jam) ada di puncak. Halaman baru tidak menggambar apa pun di sana.

## Jari

- Satu jari menutup sekitar 7 mm, yaitu 56 piksel (`FINGER` di `src/draw.c`). Tombol sedikitnya 56 piksel. Ikon yang digambar lebih kecil memakai `icon_button`, yang terasa sampai 56 piksel tanpa mengambil tempat tetangganya.
- Tombol utama di tengah layar atau sedikit di bawahnya. Dua tombol yang berlawanan akibatnya tidak bersebelahan.
- Bergerak lebih dari 18 piksel (`TAP_TRAVEL`) adalah usapan, bukan ketukan. Di baris ketikan 12 piksel, karena satu huruf hanya selebar itu.
- Yang digeser mengikuti jari piksel demi piksel. Ia tidak melompat saat jarinya mulai bergerak, berbalik, atau diangkat, dan tetap di sana bila halamannya digambar ulang.
- Tombol huruf adalah satu-satunya yang lebih sempit dari 56 piksel: sepuluh huruf sebaris hanya menyisakan 31. Sebagai gantinya tombolnya setinggi 59 piksel, hurufnya terlihat di atas selagi ditekan, dan jari boleh bergeser sebelum diangkat.
- **Kembali selalu bisa dengan dua cara:** mengusap ke kanan dari tepi kiri, dan panah di puncak. Tidak ada halaman yang memakai usapan itu untuk hal lain. Pengecualiannya papan ketik, supaya ketikan tidak hilang karena tergeser; di sana hanya tanda silang di bawah.
- Ketukan ganda karena ragu tidak boleh merusak: tombol yang membuka halaman tidak boleh jatuh di atas tombol lain yang langsung bekerja.
- Sentuhan yang dimulai sebelum halaman barunya terlihat tidak berbuat apa-apa, kecuali di panah kembali. `ui_touch` membuangnya untuk semua tombol, baris, dan geseran, jadi halaman baru tidak perlu mengurusnya.
- Yang sulit dikembalikan (menghapus, mematikan, volume keras) ditanya sekali. Yang mudah dikembalikan langsung dikerjakan, dengan urungkan bila perlu.

## Warna

| Nama di kode | Dipakai untuk | Awal |
|---|---|---|
| `colors.ground` | latar | hitam `#000000` |
| `colors.ink` | tulisan utama | putih `#FFFFFF` |
| `colors.dim` | keterangan | `#BBADB3` |
| `colors.accent` | satu hal terpenting, dan yang sedang dipilih | Koral `#FF86A5` |
| `SURFACE` | petak dan tombol bundar | `#241B20` |
| `raised_color` | di atas petak | `#3A2D34` |

- **Jangan menulis angka warna di halaman.** Koleksi mengikuti warna pilihan pengguna, layar putar dan lirik mengikuti sampul. Angka tetap akan salah di keduanya.
- Satu halaman, satu aksen. Kalau dua hal beraksen, tidak ada yang terpenting.
- Keadaan tidak pernah hanya ditunjukkan dengan warna: yang dipilih juga bertanda centang.
- Kontras tulisan terhadap latarnya sedikitnya 4,5, dan 3 untuk tulisan besar atau yang memang belum waktunya dibaca.

## Huruf dan ikon

| Nama | Ukuran | Dipakai untuk |
|---|---|---|
| `F16` | 16 | keterangan di bawah judul dan baris |
| `F18`, `F18B` | 18 | isi, nama baris |
| `F21X`, `F22X` | 21, 22 | judul halaman |
| `F25X`, `F30X`, `F40X` | 25, 30, 40 | lirik, judul lagu, angka |
| `F72X` | 72 | jam; hanya berisi angka |
| `I16` sampai `I44` | 16 sampai 44 | ikon dari `src/icons.h` |

- Tidak ada ukuran lain dan tidak ada huruf lain. Di bawah 16 tidak terbaca di layar 1,8 inci.
- **Huruf menu besar** menaikkan 16 sampai 22 sekitar 3 piksel. Karena itu tinggi dan letak dihitung dari `tall(F16)`, `list_top()`, dan `under_title()`, bukan ditulis sebagai angka.
- Halaman yang susunannya terkunci pada satu ukuran didaftarkan di `own_letters` (`src/ui.c`). Itu pengecualian; halaman pilihan biasa tidak termasuk.
- Ikon baru diambil dari Material Icons Round, ditambahkan di `src/icons.h` dan `tools/make_icons.py`. Pakai dulu yang sudah ada.

## Tulisan

- Setiap tulisan ada di `src/text.h` dan `src/text.c` dalam empat bahasa sekaligus: Indonesia, Inggris, Mandarin sederhana, Mandarin tradisional.
- Bahasa sehari-hari, pendek, tanpa istilah teknis: "Suara lewat kabel", bukan "Output routing". Menyapa dengan "kamu" bila perlu menyapa.
- Tombol menyebut akibatnya: **Unduh lirik**, bukan **OK**.
- Pesan kesalahan menyebut apa yang terjadi dan apa yang bisa dilakukan sekarang, dan selalu punya jalan keluar. Tidak menyalahkan pengguna dan tidak menampilkan kode.
- Huruf besar hanya di awal kalimat dan pada nama.
- Yang tidak diketahui tidak ditebak: angka yang belum ada tidak ditampilkan, atau ditulis "belum diketahui".
- Yang memakan waktu lebih dari sekejap langsung menjawab ketukannya ("Menyalakan…"), dan bisa dibatalkan.

## Halaman baru

Halaman pilihan hampir selalu cukup dengan `option()` untuk tiap baris lalu `show_options()`:

```c
static void show_nap(void)
{
    option(IC_REMOVE, text(T_OFF), "", !nap.until && !nap.at_end, pick_nap, 0);
    option(IC_MUSIC_NOTE, text(T_NAP_END), "", nap.at_end, pick_nap, -1);
    show_options(text(T_NAP), nap.until && nap_text(s, sizeof(s)) ? s : NULL);
}
```

Judulnya, tepi bulatnya, huruf besarnya, dan ketukan yang terlambat sudah ikut terurus. Baris yang hanya untuk dibaca memakai `nothing` sebagai aksinya; `NULL` membuatnya pudar, artinya "sekarang tidak bisa".

Untuk sesuatu di atas daftarnya, misalnya satu angka besar atau contoh, pakai `roll_create` dengan `.head` yang lebih tinggi lalu `page_title`, seperti `show_sounds`. Susun sendiri seluruhnya hanya kalau halamannya memang untuk dilihat, misalnya jam atau volume.

- Dari halaman mana pun, yang dicari paling jauh tiga ketukan dari beranda.
- Setelan baru ditaruh di sebelah hal yang diaturnya. Pengaturan hanya untuk yang berlaku di seluruh aplikasi.
- Halaman Pengaturan sendiri tidak bertambah panjang. Tiga petak di atasnya untuk yang diganti tiap hari (Bluetooth, USB Audio, Equalizer); setelan lain masuk ke kelompoknya (`show_sound`, `show_looks`, `show_screen`, `show_privacy`, `show_device` di `src/ui.c`). Keterangan di bawah nama kelompok menyebut isinya, bukan keadaannya.
- Kabar yang tidak mendesak hanya sebuah titik di ikonnya, tanpa pesan yang menyela. Karena keadaan tidak boleh hanya warna, halaman yang dituju menyebutnya dengan kata-kata.
- Nilai awal dipilih supaya orang yang tidak pernah membuka Pengaturan pun nyaman.
- Tidak ada yang bergerak selama tidak ada yang melihat: animasi berhenti saat layar redup atau mati, karena itu baterai.

## Cara memeriksanya

1. **Dilihat.** Ambil gambarnya di pengujian dengan `shot("nama")`, lalu buka beberapa sekaligus: `bash tools/periksa.sh gambar build/periksa/lihat.png nama1 nama2`. Gambarnya dipotong bulat seperti di Disc.
2. **Diukur.** Di `tests/sim.c`, `whole("nama")` menggulir seluruh daftar dan memeriksa bahwa semua tulisan utuh dan tidak bertumpuk. Apakah letaknya pas di tepi bulat tetap harus dilihat. `whole_still()` untuk halaman yang diam.
3. **Dalam empat bahasa dan dua ukuran huruf.** Tambahkan halamannya ke `part_besar`: bagian itu membuka tiap halaman yang disebut di sana dengan huruf besar, sekali untuk tiap bahasa (`layar-besar1` sampai `layar-besar8`). Yang dibuka dari menu lagu masuk ke `part_menu`.
4. **Nama yang panjang.** Coba dengan judul dan nama headphone yang tidak muat di satu baris.
