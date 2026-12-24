"""Рисунки неба для обоих вариантов палитры."""
import math


def landscape_tables(lines, data):
    pens = []
    first_sky = 1
    lines.append("FIRST_SKY_TILE = 1")
    sky_glyphs = []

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
                    sky_ids[key] = first_sky + len(sky_glyphs)
                    sky_glyphs.append(glyph)
                    pens.append(pen)
                rows.append(sky_ids[key])
        if name.startswith("star"):
            lines.append(f"STAR_ID{name[-1]} = {rows[0]}")
        else:
            if name != "stormEdge":
                data(name, [width//8, height//8, *rows])
        return rows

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
    # Непрерывная волна по восьмипиксельным полосам, со склонами и плоскими гребнями.
    stamp("storm0", 8, 8, 3, lambda x, y: True)
    crests = (1, 3, 5, 7, 7, 5, 3, 3, 5, 5, 3, 1, 1, 3, 3, 1)
    sequence = []
    for left, right in zip(crests, crests[1:]+crests[:1]):
        sequence.extend(stamp("stormEdge", 8, 8, 3, lambda x,y: y < (8*left + x*(right-left)+4)//8))
    data("stormLips", sequence)
    stars = [((2, 5),), ((6, 2),), ((4, 3),(4, 4)),
             ((1, 2),(2, 2),(3, 2),(2, 1),(2, 3)),
             ((4, 1),(4, 2),(2, 3),(3, 3),(4, 3),(5, 3),(6, 3),(4, 4),(4, 5))]
    for n, points in enumerate(stars):
        stamp(f"star{n}", 8, 8, 4 if n < 2 else 2, lambda x, y: (x, y) in points)
    assert 2*first_sky + len(sky_glyphs) <= 256
    lines.append(f"TILE_COUNT = {first_sky+len(sky_glyphs)}")
    lines.append("    ALIGN 8")
    data("skyGlyphs", [row for glyph in sky_glyphs for row in glyph])
    # Для каждой серии одинаковых красок храним границу и номер краски.
    runs = []
    for i, pen in enumerate(pens, 1):
        if i == len(pens) or pens[i] != pen:
            runs.extend((first_sky+i, pen))
    data("skyPenRuns", runs)
