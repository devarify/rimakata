"""Tulisan di halaman Releases untuk satu versi, dari assets/yang-baru.txt: Indonesia dulu, lalu Inggris.
catatan_rilis.py <versi>"""
import pathlib, re, sys
version = sys.argv[1]; rows = []; here = False
for row in pathlib.Path("assets/yang-baru.txt").read_text("utf-8").splitlines():
    row = row.strip()
    if not row or row.startswith("#"): continue
    if re.fullmatch(r"[\d.]+", row): here = row == version
    elif here: rows.append(row)
if not rows: sys.exit(f"GAGAL: assets/yang-baru.txt belum menyebut {version}")
def features(language): # a sign, then a row for each language: Indonesian, English, and the two kinds of Chinese
    return "\n".join("- **{}**: {}".format(*rows[i + 1 + language].split("|")) for i in range(0, len(rows), 5))
GUIDE = "https://github.com/devarify/rimakata/blob/main/docs/panduan-pasang.md"
print(f"""## Yang baru

{features(0)}

**Sudah memakai Rimakata 1.6.0 atau yang lebih baru?** Tidak ada yang perlu diunduh di sini. Di Disc, buka **Tentang Rimakata**, lalu **Cek pembaruan**.

**Baru pertama kali?** Unduh `rimakata.zip` di bawah, lalu ikuti [panduan pemasangan]({GUIDE}). Yang bernama *Source code* bukan aplikasinya.

## What's new

{features(1)}

**Already on Rimakata 1.6.0 or later?** There is nothing to download here. On the Disc, open **About Rimakata**, then **Check for updates**.

**New to it?** Download `rimakata.zip` below, extract it, and copy the `apps` folder to the root of the TF card. On the Disc, tap `app.json` in the file browser. *Source code* is not the app. ([Full guide]({GUIDE}), in Indonesian.)""")
