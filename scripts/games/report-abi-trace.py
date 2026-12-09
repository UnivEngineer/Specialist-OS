"""Пересобрать Markdown-индекс исполненных игровых переходов без Emu80."""

import argparse
from pathlib import Path

from campaign_abi_report import write_abi_report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True, help="Каталог результатов кампании")
    args = parser.parse_args()
    path = write_abi_report(args.out)
    if path is None:
        parser.error("В указанном каталоге нет плана или результатов кампании")
    print(path)


if __name__ == "__main__":
    main()
