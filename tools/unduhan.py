"""Berapa kali rimakata.zip tiap versi diunduh dari Releases. GitHub yang menghitungnya, dan angkanya terbuka untuk siapa saja.
Pembaruan lewat Disc dan tautan lama ke folder dist tidak lewat Releases, jadi tidak ikut terhitung.
unduhan.py [alamat lain, untuk pengujian]"""
import json, sys, urllib.error, urllib.request
where = sys.argv[1] if len(sys.argv) > 1 else "https://api.github.com/repos/devarify/rimakata/releases?per_page=100"
try:
    with urllib.request.urlopen(where, timeout=20) as r: releases = json.load(r)
    counts = [(r["tag_name"].removeprefix("v"), sum(a["download_count"] for a in r["assets"] if a["name"] == "rimakata.zip")) for r in releases]
except (urllib.error.URLError, OSError, ValueError, KeyError, TypeError) as e: sys.exit(f"GAGAL: GitHub tidak menjawab sebagaimana mestinya ({e})")
for version, count in counts + [("jumlah", sum(n for _, n in counts))]: print(f"{version:<8}{count:>7}")
