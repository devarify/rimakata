"""Buat font statis dari Red Hat Display variabel. Pakai: make_fonts.py RHD.ttf assets/fonts"""
import sys
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
src, out = sys.argv[1:3]
for name, weight in (("medium", 500), ("bold", 700), ("black", 800)):
    f = instancer.instantiateVariableFont(TTFont(src), {"wght": weight})
    f.save(f"{out}/rhd-{name}.ttf")
