"""Тайлы пейзажа 8×8. Генератор выполняется при сборке, на 8080 остаются байтовые рисунки."""
import math


# Первые два штампа каждого материала соседствуют. Редкие точки второго
# цвета дают блики и бороздки, более плотный узор смешивает цвета палитры.
# Небольшие группы точек оставляют большую часть каждой ячейки гладкой.
MATERIALS = {
    "GRASS":   ("ff ff ff ef df ff ff ff", "ff ff fb f7 ff ff ff ff"),
    "PINE":    ("ff ff ef cf ff ff ff ff", "ff ff ff fb f3 ff ff ff"),
    "MOSS":    ("ff ff cf ff ff ff fd ff", "ff fb ff ff ff f3 ff ff"),
    "SAND":    ("ff ff ff ff fe ff ff ff", "ff ff ef ff ff ff ff ff"),
    "CLAY":    ("ff ff ff e7 ff ff ff ff", "ff ff ff ff fc ff ff ff"),
    "LOAM":    ("ff ff e7 ff ff fd ff ff", "ff ff ff fb ff ff cf ff"),
    "CHALK":   ("ff ff fb f7 ff ff ff ff", "ff df bf ff ff ff ff ff"),
    "SNOW":    ("ff ff ff ff ff df ff ff", "ff ff ff fb ff ff ff ff"),
    "ICE":     ("ff ff fd fb ff ff ff ff", "ff ef df ff ff ff ff ff"),
    "SHALE":   ("ff ff f3 cf ff ff ff ff", "ff ff ff fc f3 ff ff ff"),
    "GRANITE": ("ff e7 ef ff ff ff fd ff", "ff ff fb f3 ff ff df ff"),
    "BASALT":  ("ff ff f9 f3 ff ff ff ff", "ff ff ff 9f 3f ff ff ff"),
}


def landscape_tables(lines, data):
    glyphs = []
    pens = []

    for name, patterns in MATERIALS.items():
        lines.append(f"MAT_{name} = {len(glyphs)}")
        for pattern in patterns:
            glyphs.append(tuple(bytes.fromhex(pattern)))
    # Маски изменяют долю точек по обе стороны перехода, а не физику грунта.
    bayer = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
    def mask_at(y):
        return sum(128 >> x for x in range(8) if bayer[y%4][x%4] < 2*y+1)
    lines.append(f"FADE_BASE = {len(glyphs)}")
    for name, patterns in MATERIALS.items():
        pattern = bytes.fromhex(patterns[0])
        for reverse in (False, True):
            glyphs.append(tuple(row | (255 ^ mask_at(7-y if reverse else y))
                                for y,row in enumerate(pattern)))
    lines.append(f"SOLID_BASE = {len(glyphs)}")
    glyphs.extend([(255,) * 8] * len(MATERIALS))
    lines.append(f"SOIL_JOIN = {len(glyphs)}")
    join_id = len(glyphs)
    join = tuple(mask_at(y) for y in range(8))
    glyphs.extend([join, join])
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
            return True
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
    # Бесшовный навес по всей ширине поля. Его нижний край всегда ниже HUD.
    # Один шаг случайного профиля соединяет две соседние высоты навеса.
    for i, lip in enumerate(((8,)*8, (1,2,2,4,5,7,7,8), (8,8,7,5,4,2,2,1),
                             (1,2,3,3,4,3,2,1), (1,1,2,2,1,1,1,1))):
        stamp(f"storm{i}", 8, 8, 3, lambda x,y: y < lip[x])
    stars = [((2, 5),), ((6, 2),), ((4, 3),(4, 4)),
             ((1, 2),(2, 2),(3, 2),(2, 1),(2, 3)),
             ((4, 1),(4, 2),(2, 3),(3, 3),(4, 3),(5, 3),(6, 3),(4, 4),(4, 5))]
    for n, points in enumerate(stars):
        stamp(f"star{n}", 8, 8, 4 if n < 2 else 2, lambda x, y: (x, y) in points)
    assert len(glyphs) + first_sky <= 256
    lines.append(f"TILE_COUNT = {len(glyphs)}")
    lines.append("    ALIGN 8")
    data("tileBits", [row for glyph in glyphs[:join_id] for row in glyph])
    lines.append("    IF HAS_COLOR_BG")
    data("joinBits", list(join)*2)
    lines.append("    ELSE")
    data("joinBits", [v if i%2 else 255^v for i,v in enumerate(join)]*2)
    lines.append("    ENDIF")
    data("rockAndSkyBits", [row for glyph in glyphs[join_id+2:] for row in glyph])
    data("skyPens", pens)
    # Две линзы породы в цикле из 64 полос, с плавной кровлей и подошвой.
    top, bottom = [], []
    for x in range(64):
        mid = 8 + round(2.7*math.sin(x*math.tau/32) + 1.4*math.sin(x*math.tau/17))
        spread = max(0, round(3.2*math.cos(x*math.tau/34)+math.sin(x*math.tau/11)))
        top.append(mid-spread)
        bottom.append(mid+spread)
    # Верх, низ и наклон обеих кромок упакованы по одному байту на колонку.
    data("rockSpan", [(a << 4) | b for a,b in zip(top,bottom)])
    def slope(heights, x):
        delta = heights[(x+1)%64] - heights[(x-1)%64]
        return 2 if delta > 0 else 0 if delta < 0 else 1
    data("rockFaces", [16*slope(top,x)+3+slope(bottom,x) for x in range(64)])
