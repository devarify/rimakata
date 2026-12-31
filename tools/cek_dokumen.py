"""Dokumen yang tertinggal menyesatkan yang membacanya berikutnya. Diperiksa:
- tiap tautan dan jangkar di dokumen menunjuk ke sesuatu;
- docs/fitur.md menyebut setiap bagian uji (tests/run.sh --daftar) dan setiap file src/*.c, dan tidak menyebut yang tidak ada;
- panduan kerja, yang tidak ikut Git, tidak ditautkan dari dokumen yang diterbitkan; kalau ada di sini, isinya juga diperiksa."""
import os, pathlib, re, subprocess, sys
root = pathlib.Path(__file__).resolve().parent.parent; os.chdir(root)
good = 0; bad = []
def ok(fine, what):
    global good
    if fine: good += 1
    else: bad.append(what)
def text(path): return path.read_text(encoding="utf-8")
def prose(t): return re.sub(r"```.*?```", "", t, flags=re.S)
def anchor(h):
    h = re.sub(r"[`*_]|\[([^\]]*)\]\([^)]*\)", lambda m: m[1] or "", h).strip().lower()
    return re.sub(r"[^\w\- ]", "", h).replace(" ", "-")

skills = sorted(pathlib.Path(".agents/skills").glob("*/SKILL.md"))
guides = [p for p in (pathlib.Path("AGENTS.md"), pathlib.Path("DESIGN.md")) if p.exists()] + skills
public = [pathlib.Path("README.md")] + sorted(pathlib.Path("docs").glob("*.md"))
for doc in public + guides:
    for link in re.findall(r"\]\(([^)\s]+)\)", prose(text(doc))):
        if re.match(r"\w+:", link): continue
        path, _, place = link.partition("#"); target = doc.parent / path if path else doc
        ok(target.exists(), f"{doc}: {link} tidak ada")
        if doc in public: ok(not re.search(r"(^|/)(AGENTS|DESIGN)\.md$|(^|/)\.(?!github)[a-z]", path), f"{doc}: {link} tidak ikut Git")
        if place and target.is_file(): ok(place in [anchor(h) for h in re.findall(r"^#+\s+(.*)$", prose(text(target)), flags=re.M)], f"{doc}: {link}, judulnya tidak ada")

map_ = text(pathlib.Path("docs/fitur.md")); named = set(re.findall(r"`([^`\n]+)`", map_))
parts = subprocess.run(["bash", "tests/run.sh", "--daftar"], capture_output=True, text=True).stdout.split()
ok(len(parts) > 100, "tests/run.sh --daftar tidak menjawab")
for p in parts: ok(p in named, f"docs/fitur.md tidak menyebut bagian uji {p}")
for p in sorted(n for n in named if re.fullmatch(r"(layar|pemutar|gambar)-[\w-]+", n)): ok(p in parts, f"docs/fitur.md menyebut bagian uji {p}, yang tidak ada")
sources = {p.name for p in pathlib.Path("src").glob("*.c")}
for s in sorted(sources): ok(s in named, f"docs/fitur.md tidak menyebut src/{s}")
for s in sorted(n for n in named if re.fullmatch(r"\w+\.c", n)): ok(s in sources or pathlib.Path("tests", s).exists(), f"docs/fitur.md menyebut {s}, yang tidak ada")

guide = text(guides[0]) if skills else ""
for s in skills:
    head = re.match(r"---\nname: ([a-z0-9-]+)\ndescription: (.+)\n---\n", text(s))
    ok(head and head[1] == s.parent.name, f"{s}: kepalanya harus name (sama dengan foldernya) dan description")
    ok(f"{s.parent.name}/SKILL.md" in guide, f"AGENTS.md tidak menyebut {s.parent.name}")
for b in bad: print("GAGAL:", b)
print(f"dokumen: {good} lulus, {len(bad)} gagal"); sys.exit(bool(bad))
