#!/usr/bin/env python3
"""make_icon.py [icon.png] - FruitDoom's home-screen icon: a red apple in a green marine's helmet visor, over a
crosshair on dark, rusty metal. Our own drawing (flat colors, heavy outlines), made here with Pillow: no game artwork
is used."""
import os, sys
from PIL import Image, ImageDraw

out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'icon.png')
S, F = 1024, 256
LINE = (24, 10, 8, 255)

tile = Image.new('RGBA', (S, S))
td = ImageDraw.Draw(tile)
for y in range(S):   # dark metal, rust toward the bottom
    t = y / (S - 1)
    td.line([(0, y), (S, y)], fill=(int(52 + 40 * t), int(40 - 10 * t), int(36 - 16 * t), 255))
for x in (150, 874):   # rivets
    for y in (150, 874):
        td.ellipse((x - 26, y - 26, x + 26, y + 26), fill=(120, 96, 80, 255), outline=LINE, width=8)
# crosshair behind the apple
red = (232, 73, 44, 255)
td.ellipse((132, 132, 892, 892), outline=red, width=26)
for a, b in (((512, 70), (512, 250)), ((512, 774), (512, 954)), ((70, 512), (250, 512)), ((774, 512), (954, 512))):
    td.line([a, b], fill=red, width=26)

d = ImageDraw.Draw(tile)
# the apple
d.ellipse((262, 300, 538, 820), fill=(196, 28, 28, 255), outline=LINE, width=18)
d.ellipse((486, 300, 762, 820), fill=(196, 28, 28, 255), outline=LINE, width=18)
d.rectangle((400, 330, 624, 800), fill=(196, 28, 28, 255))
d.line([(400, 812), (624, 812)], fill=LINE, width=18)
d.ellipse((330, 390, 420, 520), fill=(240, 110, 96, 255))   # shine
# stem and leaf
d.line([(512, 330), (540, 200)], fill=(92, 58, 26, 255), width=34)
d.polygon([(548, 236), (690, 160), (650, 290)], fill=(70, 160, 60, 255), outline=LINE)
d.line([(548, 236), (690, 160), (650, 290), (548, 236)], fill=LINE, width=14, joint='curve')
# the visor
d.rounded_rectangle((296, 520, 728, 640), radius=50, fill=(60, 170, 70, 255), outline=LINE, width=18)
d.rounded_rectangle((340, 548, 684, 612), radius=30, fill=(16, 40, 24, 255))
d.line([(372, 566), (470, 566)], fill=(150, 230, 150, 255), width=12)

mask = Image.new('L', (S, S), 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, S - 1, S - 1), radius=224, fill=255)
im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
im.paste(tile, (0, 0), mask)
im.resize((F, F), Image.LANCZOS).save(out)
print('icon:', out)
