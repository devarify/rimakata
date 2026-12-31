"""ras.py <folder log>: tiap peringatan ThreadSanitizer sekali saja, dengan baris teratas dari kedua utasnya.
Yang keduanya menunjuk tests/ adalah kode uji yang membaca penghitung perangkat tiruan. Yang menunjuk src/ harus diperiksa;
satu yang disengaja: on_crash di src/guard.c, yang menulis baris terakhir tanpa kunci. Bagian yang terpotong batas waktu juga
disebut: yang belum sempat berjalan belum terbukti aman. Pemeriksaan biasa boleh gagal di sini, karena semuanya jauh lebih lambat."""
import collections, pathlib, re, sys
seen, cut = collections.Counter(), []
for f in sorted(pathlib.Path(sys.argv[1]).iterdir()):
    log = f.read_text(encoding="utf-8", errors="replace")
    if not re.search(r"\d+ lulus, \d+ gagal", log): cut.append(f.name)
    for w in re.findall(r"WARNING: ThreadSanitizer: .*?(?=\n={10})", log, flags=re.S):
        kind = re.match(r"WARNING: ThreadSanitizer: ([^(\n]+)", w)[1].strip()
        tops = []
        for part in re.split(r"\n\s*\n", w): # the first line of ours in each stack
            frames = re.findall(r"^\s+#\d+ (\S+) ((?!\S*libsanitizer/)\S*?(?:src|tests)/\S+)", part, flags=re.M)
            if frames: tops.append((frames[0][0], re.sub(r".*?((?:src|tests)/)", r"\1", frames[0][1])))
        seen[(kind, " <> ".join(f"{a} {b}" for a, b in tops[:2]))] += 1
ours = {k: n for k, n in seen.items() if "src/" in k[1] and "on_crash" not in k[1]}
for (kind, where), n in sorted(seen.items(), key=lambda x: x[0] not in ours): print(f"{'PERIKSA' if (kind, where) in ours else 'uji    '} {n}x {kind}: {where}")
for name in cut: print(f"PERIKSA tidak selesai: {name}")
print(f"ras: {sum(seen.values())} peringatan, {len(ours)} tempat menyentuh src/, {len(cut)} bagian tidak selesai")
sys.exit(bool(ours or cut))
