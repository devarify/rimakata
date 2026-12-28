"""Font ikon kecil dari Material Icons Round. Pakai: make_icons.py MaterialIconsRound-Regular.otf MaterialIconsRound-Regular.codepoints
Hasil: assets/fonts/ikon.otf dan src/icons.h"""
import sys
from fontTools import subset
names = """play_arrow pause skip_next skip_previous shuffle repeat repeat_one favorite favorite_border lyrics queue_music album person sell
playlist_play playlist_add playlist_remove music_note settings more_horiz expand_more chevron_left add remove check check_circle wifi delete
folder_open close backspace graphic_eq refresh logout language memory space_bar keyboard_capslock queue_play_next volume_up tune bluetooth headphones info share usb palette bedtime bolt hearing search all_inclusive lock travel_explore battery_std brightness_6 wallpaper timer thermostat battery_saver keyboard_arrow_up schedule whatshot format_size""".split()
font, codes = sys.argv[1:3]
table = dict(l.split() for l in open(codes))
subset.main([font, "--unicodes=" + ",".join(table[n] for n in names), "--no-layout-closure", "--layout-features=", "--output-file=assets/fonts/ikon.otf", "--desubroutinize", "--no-hinting"])
with open("src/icons.h", "w", newline="\n") as f:
    f.write("/* Dibuat oleh tools/make_icons.py dari Material Icons (Google, Apache 2.0). */\n#ifndef RK_ICONS_H\n#define RK_ICONS_H\n")
    for n in names:
        f.write('#define IC_%s "%s"\n' % (n.upper(), "".join("\\x%02X" % b for b in chr(int(table[n], 16)).encode())))
    f.write("#endif\n")
