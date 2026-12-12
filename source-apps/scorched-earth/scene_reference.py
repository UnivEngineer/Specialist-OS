"""Попиксельный эталон пейзажа для проверок растра и цвета в Emu80."""


def sky_address(sym, col, row):
    hud = sym["HUD_END"]
    if row < hud:
        return sym["terrainMask"] + 256*col + row
    return sym["skyTail"] + col*(sym["SKY_ROWS"]-hud) + row-hud


def sky_tile(mem, sym, col, y):
    return mem[sky_address(sym, col, y//8)] if y//8 < sym["SKY_ROWS"] else 0


def ground_tile(mem, sym, col, y):
    if "soilNodes" not in sym:
        return mem[sym["sceneTiles"] + col*32 + y//8]
    row = y//8 - sym["FIRST_SOIL_ROW"]
    if row < 0:
        theme = int.from_bytes(mem[sym["themeTable"]:sym["themeTable"]+2], "little")
        return mem[theme]
    return mem[sym["sceneTiles"] + col*sym["SOIL_ROWS"] + row]


def soil_source(mem, sym, col, y):
    """Восстановить исходный Y по сериализованной полосе, минуя рабочий кэш."""
    top = sym["SOIL_TOP"]
    if y < top or not mem[sym["soilTouched"] + col]:
        return y
    pos = sym["soilStreams"] + col*sym["SOIL_RECORD"]
    source = dest = top
    record = mem[pos:pos+sym["SOIL_RECORD"]]
    if mem[sym["soilTouched"] + col] == 1:
        for count, first in zip(record[::2], record[1::2]):
            end = dest + (count & 127)
            if y < end:
                return first if count & 128 else first+y-dest
            dest = end
        raise AssertionError((col, y, dest))
    for byte in record:
        for shift in range(7, -1, -1):
            if byte & (1 << shift):
                source += 1
            elif dest == y:
                return source
            else:
                dest += 1
    raise AssertionError((col, y, source, dest))


def scene_bits(mem, sym, col, y, mask):
    if y < sym["HUD_END"] or mask == 0:
        t = sky_tile(mem, sym, col, y)
        return mem[sym["skyGlyphs"] + 8*(t-sym["FIRST_SKY_TILE"]) + y%8] if t else 0
    if mask != 255:
        return mask
    y = soil_source(mem, sym, col, y)
    t = ground_tile(mem, sym, col, y)
    def height(nodes, i):
        at = sym[nodes] + col
        return (8*mem[at] + i*(mem[at+1]-mem[at]) + 4)//8

    if t < sym["FADE_BASE"]:
        return mem[sym["tileBits"] + 8*t + y%8]
    if t < sym["SOLID_BASE"]:
        index = t - sym["FADE_BASE"]
        if "soilNodes" in sym:
            theme = int.from_bytes(mem[sym["themeTable"]:sym["themeTable"]+2], "little")
            edges = [] if index & ~1 == mem[theme+3] else [("soilNodes", y-64), ("subsoilNodes", y-64)]
            if any(mem[sym["roofNodes"]+col+i] != mem[sym["floorNodes"]+col+i] for i in (0, 1)):
                edges += [("roofNodes", y%128), ("floorNodes", y%128)]
            order = ((0,8,2,10),(12,4,14,6),(3,11,1,9),(15,7,13,5))
            fill = sum(128 >> x for x in range(8) if any(
                abs(yy-height(nodes,x)) <= 9+order[y%4][x%4]//2 for nodes, yy in edges))
            return fill | mem[sym["tileBits"] + 8*index + y%8]
        pattern = mem[sym["tileBits"] + 8*(index & ~1) + y%8]
        return pattern | mem[sym["fadeUp" if index%2 else "fadeDown"] + y%8]
    if t < sym["SOIL_JOIN"]:
        return 255

    if t < sym["ROCK_EDGE"]:
        nodes = "soilNodes" if t == sym["SOIL_JOIN"] else "subsoilNodes"
        return sum(128 >> i for i in range(8) if y-64 >= height(nodes, i))
    rock = sum(128 >> i for i in range(8)
               if height("roofNodes", i) <= y%128 < height("floorNodes", i))
    return rock if t < sym["ROCK_EDGE"]+3 else 255 ^ rock
