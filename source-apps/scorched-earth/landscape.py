"""Тайлы пейзажа 8×8. Генератор выполняется при сборке, на 8080 остаются байтовые рисунки."""
import math


# Первые два штампа каждого материала соседствуют. Редкие точки второго
# цвета дают блики и бороздки, более плотный узор смешивает цвета палитры.
MATERIALS = {
    "GRASS":  ("df 7b ff ed fb de ff b7", "f7 ba ff dd ef 7b bd ff"),
    "PINE":   ("db 6d bf f6 5b ed b7 fa", "76 db b6 7d dd ab 7f d6"),
    "MOSS":   ("aa 5d ab 56 ad 7a a5 5b", "75 aa 5b ea 55 ad 56 ab"),
    "SAND":   ("ff fb ff bf fe f7 ff df", "ff ef fd ff 7f ff de ff"),
    "CLAY":   ("55 aa 55 ab 55 aa d5 aa", "55 aa 75 aa 55 ae 55 aa"),
    "LOAM":   ("a4 4a 95 52 a4 59 a5 52", "52 a5 4a 94 52 95 4a a5"),
    "CHALK":  ("bb f7 ef bf fd 6f fe fb", "df fa f7 7f de fd bb ff"),
    "SNOW":   ("ff ff fb ff ff df fe ff", "ff f7 ff ff bf ff ff fd"),
    "ICE":    ("fe fd fb b7 ef ff fd fb", "ff bf 7f fe fd fb ff ff"),
    "SHALE":  ("fc f1 c7 3e fa e7 9f 7c", "f8 e3 8f 3f fc f3 cf 7e"),
    "GRANITE":("e7 bd 7a d7 c9 3e 77 f3", "7d e7 c3 9f 6e 73 d7 8f"),
    "BASALT": ("38 71 e3 4f 3c 79 f3 c6", "e1 47 0e 1c 78 f3 c7 8e"),
}


def landscape_tables(lines, data):
    glyphs = []
    pens = []

    for name, patterns in MATERIALS.items():
        lines.append(f"MAT_{name} = {len(glyphs)}")
        for pattern in patterns:
            glyphs.append(tuple(bytes.fromhex(pattern)))
    # На стыке породы и почвы два цвета образуют наклонный пиксельный край.
    lines.append(f"ROCK_EDGE = {len(glyphs)}")
    for underside in (False, True):
        for slope in (-1, 0, 1):
            glyph = []
            for y in range(8):
                bits = 0
                for x in range(8):
                    edge = (7-x, (3, 3, 2, 2, 3, 4, 4, 3)[x], x)[slope+1]
                    stone = y >= edge if not underside else y < edge
                    if stone and ((x*5+y*3) % 17 or abs(y-edge) <= 1):
                        bits |= 128 >> x
                glyph.append(bits)
            glyphs.append(tuple(glyph))
    first_sky = len(glyphs)
    lines.append(f"FIRST_SKY_TILE = {first_sky}")

    def stamp(name, width, height, pen, pixel):
        rows = []
        for y in range(0, height, 8):
            for x in range(0, width, 8):
                glyph = tuple(sum(128 >> dx for dx in range(8) if pixel(x+dx, y+dy))
                              for dy in range(8))
                if not any(glyph):
                    rows.append(0)
                    continue
                key = (glyph, pen)
                if key not in sky_ids:
                    sky_ids[key] = len(glyphs)
                    glyphs.append(glyph)
                    pens.append(pen)
                rows.append(sky_ids[key])
        if name.startswith("star"):
            lines.append(f"STAR_ID{name[-1]} = {rows[0]}")
        else:
            data(name, [width//8, height//8, *rows])

    sky_ids = {}
    def sun(x, y):
        dx, dy = x-15, y-15
        radius = math.hypot(dx, dy)
        if radius <= 9:
            return radius < 7 or (dx-dy < 3 or (x+y) % 3 != 0)
        if 11.5 <= radius <= 14.8:
            return abs(math.sin(8*math.atan2(dy, dx))) * radius < 4
        return False

    stamp("sunStamp", 32, 32, 1, sun)
    stamp("moonStamp", 24, 24, 2, lambda x, y:
          (x-12)**2+(y-11)**2 <= 106 and (x-16)**2+(y-8)**2 > 81
          and not ((x-8)**2+(y-16)**2 < 5 and (x+y) % 2))
    def cloud(name, width, height, lobes):
        def pixel(x, y):
            bottom = height-4 - ((x//7+1) % 3 == 0)
            if y > bottom:
                return False
            if not any(((x-cx)/rx)**2+((y-cy)/ry)**2 <= 1 for cx, cy, rx, ry in lobes):
                return False
            return y < bottom-4 or (x+2*y) % (3 if y < bottom-1 else 2) != 0
        stamp(name, width, height, 3, pixel)
    cloud("cloudBank", 64, 24, ((12,17,11,5),(21,14,12,8),(32,12,12,11),
                                (43,16,10,7),(51,18,11,4)))
    cloud("cloudWisp", 40, 16, ((8,10,7,3),(15,8,7,6),(23,9,7,4),(30,11,8,2)))
    stars = [((2, 5),), ((6, 2),), ((4, 3),(4, 4)),
             ((1, 2),(2, 2),(3, 2),(2, 1),(2, 3)),
             ((4, 1),(4, 2),(2, 3),(3, 3),(4, 3),(5, 3),(6, 3),(4, 4),(4, 5))]
    for n, points in enumerate(stars):
        stamp(f"star{n}", 8, 8, 4 if n < 2 else 2, lambda x, y: (x, y) in points)
    assert len(glyphs) <= 128
    lines.append(f"TILE_COUNT = {len(glyphs)}")
    lines.append("    ALIGN 8")
    data("tileBits", [row for glyph in glyphs for row in glyph])
    data("skyPens", pens)
    # Две линзы породы в цикле из 64 полос, с плавной кровлей и подошвой.
    top, bottom, surface = [], [], []
    for x in range(64):
        mid = 8 + round(2.7*math.sin(x*math.tau/32) + 1.4*math.sin(x*math.tau/17))
        spread = max(0, round(3.2*math.cos(x*math.tau/34)+math.sin(x*math.tau/11)))
        top.append(mid-spread)
        bottom.append(mid+spread)
        surface.append(round(3+1.5*math.sin(x*math.tau/27)+math.sin(x*math.tau/13)))
    data("rockTop", top)
    data("rockEnd", bottom)
    data("surfaceDepth", surface)
    for name, heights, offset in (("rockCrest", top, 0), ("rockFoot", bottom, 3)):
        indices = []
        for x in range(64):
            rise = heights[(x+1) % 64] - heights[(x-1) % 64]
            indices.append(offset + (2 if rise > 0 else 0 if rise < 0 else 1))
        data(name, indices)
