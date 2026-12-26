# pixpicons.py OUTDIR: icons drawn here (the port's own artwork), 48, 32 and 16 pixels, 32 bits with alpha, in
# BMP form (XP reads no PNG icons):
#   pixpdisk.ico   PiXP Disk Management: an open hard disk, platter and spindle showing, a hammer across it from the left
#   pixptemp.ico   PiXP Hardware Sensors: a fan blowing at a thermometer
#   pibginfo.ico   PiBGInfo (nt4ports, pibginfo/): a monitor with lines of text in a corner of its desktop
#   doom.ico, quake.ico   for the Start menu entries of the two games of pixpports, whose programs carry no
#                  icon of their own (apps/icons, build/startmenu.tsv): a letter on a tile, nothing of the
#                  games' own artwork
# The .ico files are in the repository where they are used; this is how they were made.
import sys, math
from PIL import Image, ImageDraw
S = 384
def new(): im = Image.new("RGBA", (S, S), (0, 0, 0, 0)); return im, ImageDraw.Draw(im)
def save(im, path):
    big = im.resize((256, 256), Image.LANCZOS)
    big.save(path, format="ICO", sizes=[(48, 48), (32, 32), (16, 16)], bitmap_format="bmp")
    big.save(path[:-4] + ".png")

def disk():
    im, d = new()
    # the drive, seen from above, cover off
    d.rounded_rectangle((40, 70, 300, 360), 26, fill=(70, 76, 88, 255), outline=(30, 34, 42, 255), width=8)
    d.rounded_rectangle((58, 88, 282, 342), 16, fill=(150, 158, 170, 255))
    # platter, rings, spindle
    cx, cy, r = 160, 196, 98
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(222, 228, 236, 255), outline=(96, 104, 118, 255), width=6)
    d.ellipse((cx - 70, cy - 70, cx + 70, cy + 70), outline=(180, 188, 200, 255), width=4)
    d.ellipse((cx - 30, cy - 30, cx + 30, cy + 30), fill=(120, 128, 142, 255), outline=(60, 66, 78, 255), width=5)
    d.ellipse((cx - 11, cy - 11, cx + 11, cy + 11), fill=(236, 240, 246, 255), outline=(40, 44, 52, 255), width=4)
    d.pieslice((cx - r + 8, cy - r + 8, cx + r - 8, cy + r - 8), 200, 250, fill=(255, 255, 255, 150))
    # the arm and its pivot
    d.line((250, 318, 196, 236), fill=(52, 58, 70, 255), width=18)
    d.ellipse((230, 298, 270, 338), fill=(214, 172, 60, 255), outline=(60, 50, 20, 255), width=5)
    d.ellipse((186, 226, 206, 246), fill=(30, 34, 42, 255))
    # the hammer, from the upper right
    h = Image.new("RGBA", (S, S), (0, 0, 0, 0)); g = ImageDraw.Draw(h)
    g.rounded_rectangle((170, 150, 214, 372), 14, fill=(176, 110, 52, 255), outline=(84, 48, 18, 255), width=7)
    g.rounded_rectangle((104, 60, 300, 150), 14, fill=(92, 98, 110, 255), outline=(26, 30, 38, 255), width=8)
    g.rectangle((120, 74, 284, 92), fill=(170, 178, 192, 255))
    h = h.rotate(-42, resample=Image.BICUBIC, center=(192, 192), translate=(58, -20))
    im.alpha_composite(h)
    # (the owner, 2026-12-26: the hammer on the left side. The whole picture mirrored: the arm with it)
    return im.transpose(Image.FLIP_LEFT_RIGHT)

def sensors():
    im, d = new()
    # the fan: frame, hub, blades
    cx, cy, r = 138, 206, 124
    d.rounded_rectangle((8, 76, 268, 336), 30, fill=(58, 64, 78, 255), outline=(24, 28, 36, 255), width=8)
    d.ellipse((cx - r + 8, cy - r + 8, cx + r - 8, cy + r - 8), fill=(206, 214, 226, 255), outline=(24, 28, 36, 255), width=6)
    for k in range(5):
        a = math.radians(72 * k + 12)
        pts = []
        for t, rr in ((-0.10, 26), (0.18, 62), (0.62, 104), (0.98, 100), (0.62, 54), (0.25, 24)):
            pts.append((cx + rr * math.cos(a + t), cy + rr * math.sin(a + t)))
        d.polygon(pts, fill=(40, 118, 206, 255), outline=(14, 52, 110, 255))
    d.ellipse((cx - 30, cy - 30, cx + 30, cy + 30), fill=(30, 36, 48, 255), outline=(200, 208, 220, 255), width=5)
    # the air
    for y, x0 in ((120, 262), (206, 272), (292, 262)):
        d.line((x0, y, x0 + 30, y), fill=(60, 150, 230, 255), width=12)
        d.polygon(((x0 + 26, y - 16), (x0 + 50, y), (x0 + 26, y + 16)), fill=(60, 150, 230, 255))
    # the thermometer
    tx = 344
    d.rounded_rectangle((tx - 22, 20, tx + 22, 300), 22, fill=(250, 250, 252, 255), outline=(40, 44, 54, 255), width=8)
    d.ellipse((tx - 40, 268, tx + 40, 348 + 0), fill=(250, 250, 252, 255), outline=(40, 44, 54, 255), width=8)
    d.ellipse((tx - 26, 282, tx + 26, 334), fill=(222, 44, 36, 255))
    d.rectangle((tx - 9, 150, tx + 9, 300), fill=(222, 44, 36, 255))
    for y in (60, 100, 140):
        d.line((tx - 14, y, tx + 2, y), fill=(40, 44, 54, 255), width=6)
    return im

def tile(letter, top, bottom, ink):
    from PIL import ImageFont
    im, d = new()
    for y in range(24, 360):
        t = (y - 24) / 336.0
        d.line((24, y, 360, y), fill=tuple(int(top[k] + (bottom[k] - top[k]) * t) for k in range(3)) + (255,))
    mask = Image.new("L", (S, S), 0); ImageDraw.Draw(mask).rounded_rectangle((24, 24, 360, 360), 48, fill=255)
    im.putalpha(mask); d = ImageDraw.Draw(im)
    d.rounded_rectangle((24, 24, 360, 360), 48, outline=(20, 14, 10, 255), width=10)
    font = ImageFont.truetype("DejaVuSans-Bold.ttf", 270)
    box = d.textbbox((0, 0), letter, font=font)
    x = (S - (box[2] - box[0])) / 2 - box[0]; y = (S - (box[3] - box[1])) / 2 - box[1]
    d.text((x + 8, y + 8), letter, font=font, fill=(0, 0, 0, 150))
    d.text((x, y), letter, font=font, fill=ink)
    return im

def bginfo():
    # PiBGInfo: a monitor whose desktop has lines of text in its upper right corner (what the program writes)
    im, d = new()
    d.rounded_rectangle((20, 40, 364, 290), 22, fill=(52, 58, 70, 255), outline=(20, 24, 32, 255), width=8)
    for y in range(62, 268):
        t = (y - 62) / 206.0
        d.line((42, y, 342, y), fill=(int(40 + 30 * t), int(104 + 60 * t), int(190 - 40 * t), 255))
    d.polygon(((42, 268), (42, 226), (130, 196), (230, 226), (342, 204), (342, 268)), fill=(70, 150, 60, 255))
    for k, w in enumerate((120, 90, 132, 70, 104)):
        y = 82 + k * 24
        d.rectangle((326 - w, y, 326, y + 10), fill=(255, 255, 255, 255))
        d.rectangle((326 - w - 46, y, 326 - w - 10, y + 10), fill=(255, 226, 120, 255))
    d.rectangle((166, 290, 218, 326), fill=(52, 58, 70, 255), outline=(20, 24, 32, 255), width=6)
    d.rounded_rectangle((104, 322, 280, 350), 10, fill=(52, 58, 70, 255), outline=(20, 24, 32, 255), width=6)
    return im

out = sys.argv[1]
save(bginfo(), out + "/pibginfo.ico")
save(tile("D", (122, 72, 38), (58, 30, 14), (236, 208, 160, 255)), out + "/doom.ico")
save(tile("Q", (96, 84, 72), (40, 34, 30), (226, 120, 40, 255)), out + "/quake.ico")
save(disk(), out + "/pixpdisk.ico"); save(sensors(), out + "/pixptemp.ico")
