"""Buat dist/rimakata.zip: hanya apps/rimakata, siap diekstrak ke kartu TF. Hasilnya selalu sama untuk isi yang sama.
Sidik jari SHA-256 tiap file ditulis ke dist/SHA256SUMS; periksa dengan: cd dist && sha256sum -c SHA256SUMS"""
import hashlib, pathlib, zipfile
dist = pathlib.Path(__file__).resolve().parent.parent / "dist"
with zipfile.ZipFile(dist / "rimakata.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for f in sorted((dist / "apps" / "rimakata").iterdir()):
        info = zipfile.ZipInfo(f.relative_to(dist).as_posix(), (2026, 1, 1, 0, 0, 0))
        info.compress_type, info.create_system = zipfile.ZIP_DEFLATED, 3
        info.external_attr = (0o100755 if f.suffix in ("", ".sh", ".1") else 0o100644) << 16
        z.writestr(info, f.read_bytes())
names = ["rimakata.zip"] + sorted(f.relative_to(dist).as_posix() for f in (dist / "apps" / "rimakata").iterdir())
with open(dist / "SHA256SUMS", "w", encoding="ascii", newline="\n") as out:
    for name in names:
        out.write(f"{hashlib.sha256((dist / name).read_bytes()).hexdigest()}  {name}\n")
