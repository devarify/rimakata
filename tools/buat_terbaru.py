"""Buat dist/terbaru, daftar isi rilis yang dibaca Rimakata saat mencari pembaruan.
buat_terbaru.py <versi> <kunci pribadi> <kunci umum> <folder dist>

Baris pertama nama dan versi, lalu SHA-256, ukuran, dan nama tiap file di apps/rimakata. Baris terakhir tanda tangan
ECDSA P-256 atas semua baris di atasnya. Rimakata hanya memasang file yang cocok dengan daftar yang tanda tangannya sah.
Tanda tangan baru hanya dibuat bila daftarnya berubah, jadi membangun ulang versi yang sama memberi file yang sama."""
import base64, hashlib, pathlib, re, subprocess, sys, tempfile
version, private, public, dist = sys.argv[1], pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3]), pathlib.Path(sys.argv[4])
MARK = "tanda "
def genuine(text, signature):
    with tempfile.NamedTemporaryFile() as f:
        f.write(signature); f.flush()
        return subprocess.run(["openssl", "dgst", "-sha256", "-verify", str(public), "-signature", f.name], input=text.encode("ascii"), capture_output=True).returncode == 0
if not re.fullmatch(r"\d{1,3}\.\d{1,3}\.\d{1,3}", version): sys.exit(f"versi {version} tidak berbentuk 1.2.3")
rows = []
for f in sorted((dist / "apps" / "rimakata").iterdir()):
    if not re.fullmatch(r"[A-Za-z0-9_-][A-Za-z0-9._-]{0,38}", f.name): sys.exit(f"nama {f.name} tidak akan diterima Rimakata")
    data = f.read_bytes(); rows.append(f"{hashlib.sha256(data).hexdigest()} {len(data)} {f.name}\n")
text, out = f"Rimakata {version}\n" + "".join(rows), dist / "terbaru"
old = out.read_text("ascii") if out.exists() else ""
if old.startswith(text + MARK) and genuine(text, base64.b64decode(old[len(text) + len(MARK):])): sys.exit()
if not private.exists():
    print(f"dist/terbaru TIDAK diperbarui: kunci {private} tidak ada. Jangan unggah dist tanpa daftar yang cocok."); sys.exit()
signature = subprocess.run(["openssl", "dgst", "-sha256", "-sign", str(private)], input=text.encode("ascii"), capture_output=True, check=True).stdout
if not genuine(text, signature): sys.exit(f"{private} bukan pasangan {public}")
with open(out, "w", encoding="ascii", newline="\n") as f: f.write(text + MARK + base64.b64encode(signature).decode() + "\n")
print(f"dist/terbaru: Rimakata {version}, {len(rows)} file, ditandatangani")
