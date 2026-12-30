"""jajar.py <folder> <keluar.png> <nama>...: beberapa layar berdampingan, dipotong bundar, untuk dilihat sekaligus"""
import sys
from PIL import Image, ImageDraw
folder, out, names = sys.argv[1], sys.argv[2], sys.argv[3:]
mask = Image.new("L", (1440, 1440), 0); ImageDraw.Draw(mask).ellipse((0, 0, 1439, 1439), fill=255); mask = mask.resize((360, 360), Image.LANCZOS)
cols = min(6, len(names)); rows = (len(names) + cols - 1) // cols
sheet = Image.new("RGB", (372 * cols, 372 * rows), (70, 70, 76))
for i, n in enumerate(names): sheet.paste(Image.open(f"{folder}/{n}.png").convert("RGB"), (i % cols * 372 + 6, i // cols * 372 + 6), mask)
sheet.save(out)
