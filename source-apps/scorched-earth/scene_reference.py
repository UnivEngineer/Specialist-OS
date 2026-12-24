"""Попиксельный эталон пейзажа для проверок растра и цвета в Emu80."""


def sky_address(sym, col, row):
    return sym["terrainMask"] + 256*col + row


def sky_tile(mem, sym, col, y):
    return mem[sky_address(sym, col, y//8)] if y//8 < sym["SKY_ROWS"] else 0


def scene_bits(mem, sym, col, y, mask):
    if y < sym["MASK_TOP"] or mask == 0:
        t = sky_tile(mem, sym, col, y)
        return mem[sym["skyGlyphs"] + 8*(t-sym["FIRST_SKY_TILE"]) + y%8] if t else 0
    return mask
