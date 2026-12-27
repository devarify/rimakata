"""Buat dist/rimakata.zip: hanya apps/rimakata, siap diekstrak ke kartu TF. Hasilnya selalu sama untuk isi yang sama."""
import pathlib, zipfile
dist = pathlib.Path(__file__).resolve().parent.parent / "dist"
with zipfile.ZipFile(dist / "rimakata.zip", "w", zipfile.ZIP_DEFLATED) as z:
    for f in sorted((dist / "apps" / "rimakata").iterdir()):
        info = zipfile.ZipInfo(f.relative_to(dist).as_posix(), (2026, 1, 1, 0, 0, 0))
        info.compress_type, info.create_system = zipfile.ZIP_DEFLATED, 3
        info.external_attr = (0o100755 if f.suffix in ("", ".sh", ".1") else 0o100644) << 16
        z.writestr(info, f.read_bytes())
