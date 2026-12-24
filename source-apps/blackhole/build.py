"""Сборка игры Black Hole и проверка EXE на модели Intel 8080."""

import argparse
import os
import shutil

import game

TICKS = "D:/Projects/RetroPC/Specialist/MySoft/z88dk/bin/z88dk-ticks.exe"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="проверить собранную игру на модели 8080")
    parser.add_argument("--count", type=int, default=40, choices=(20, 24, 28, 32, 36, 40, 48))
    parser.add_argument("--ticks", default=os.environ.get("Z88DK_TICKS") or shutil.which("z88dk-ticks") or TICKS)
    args = parser.parse_args()
    game.OUT.mkdir(parents=True, exist_ok=True)
    game.build(args.count)
    if args.check:
        if not __debug__:
            raise RuntimeError("Для сверки запустите Python без -O")
        import check_game
        check_game.check(args.ticks)
        if args.count == 40:
            for profile in game.LEGACY:
                check_game.check(args.ticks, profile)


if __name__ == "__main__":
    main()
