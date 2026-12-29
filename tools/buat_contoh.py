"""Buat satu lagu pendek (hening, 3 detik) per format untuk menguji pembaca tag. Perlu ffmpeg. Hasil: tests/contoh"""
import pathlib, struct, subprocess, zlib
out = pathlib.Path(__file__).resolve().parent.parent / "tests" / "contoh"; out.mkdir(exist_ok=True)
chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
raw = b"".join(b"\0" + b"\xff\x86\xa5" * 32 for _ in range(32))
png = out / "sampul.png"
png.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 32, 32, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
WORDS = "[00:01.00]satu\n[00:02.00]dua"
def make(name, *options, art=False, lyrics="lyrics"):
    cmd = ["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-t", "3", "-i", "anullsrc=r=44100:cl=stereo"]
    if art: cmd += ["-i", str(png), "-map", "0:a", "-map", "1:v", "-c:v", "copy", "-disposition:v", "attached_pic", "-metadata:s:v", "comment=Cover (front)"]
    tags = {"title": "Júdul 夜", "artist": "Artis", "album": "Album X", "track": "3/9", "date": "2011-03-04", lyrics: WORDS}
    cmd += [x for k, v in tags.items() for x in ("-metadata", f"{k}={v}")] + ["-fflags", "+bitexact", *options, str(out / name)]
    subprocess.run(cmd, check=True)
make("a.flac", "-c:a", "flac", art=True)
make("b.mp3", "-c:a", "libmp3lame", "-b:a", "64k", "-id3v2_version", "3", art=True, lyrics="lyrics-eng")
make("c.mp3", "-c:a", "libmp3lame", "-q:a", "9", "-id3v2_version", "4", "-write_id3v1", "1", art=True, lyrics="lyrics-eng")
make("d.m4a", "-c:a", "aac", "-b:a", "32k", art=True)
make("e.ogg", "-c:a", "libvorbis")
make("f.opus", "-c:a", "libopus", "-b:a", "16k")
make("g.wav", "-c:a", "pcm_u8")
make("h.aiff", "-c:a", "pcm_s8", "-write_id3v2", "1")
make("i.aac", "-c:a", "aac", "-b:a", "32k", "-f", "adts", "-write_id3v2", "1", lyrics="lyrics-eng")
make("k.mp3", "-c:a", "libmp3lame", "-b:a", "64k", "-write_xing", "0", art=True, lyrics="lyrics-eng")
item = lambda k, v, flags=0: struct.pack("<II", len(v), flags) + k.encode() + b"\0" + v
items = [item("Title", "Júdul 夜".encode()), item("Artist", b"Artis"), item("Album", b"Album X"), item("Track", b"3/9"), item("Year", b"2011"), item("Lyrics", WORDS.encode()), item("Cover Art (Front)", b"c.png\0" + png.read_bytes(), 2)]
body = b"".join(items); foot = lambda flags: b"APETAGEX" + struct.pack("<IIII", 2000, len(body) + 32, len(items), flags) + bytes(8)
(out / "j.ape").write_bytes(b"MAC \x96\x0f" + bytes(3000) + foot(0xA0000000) + body + foot(0x80000000))
png.unlink()
