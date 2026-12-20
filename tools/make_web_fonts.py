#!/usr/bin/env python3
"""
Makes the web fonts of the manual and the website (docs/_static/fonts) from the fonts of the application (fonts/).

    python3 tools/make_web_fonts.py <STIXTwoMath-Regular.otf>

Needs fonttools and brotli. STIX Two Math (SIL Open Font License) comes from https://github.com/stipub/stixfonts; TeX
distributions also have it (fonts/opentype/public/stix2-otf). The font files only change when a font is updated: they
are in the repository, and building the manual does not run this script.
"""

import pathlib
import shutil
import sys

from fontTools import subset

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / 'docs' / '_static' / 'fonts'

# Text: Latin, Greek, punctuation, arrows, mathematical signs, keyboard symbols.
TEXT = 'U+0000-024F,U+0370-03FF,U+1E00-1EFF,U+2000-206F,U+2070-209F,U+20A0-20BF,U+2100-214F,U+2190-21FF,U+2200-22FF,' \
       'U+2300-23FF,U+25A0-25FF,U+2713,U+2717'
# Phonetic symbols, modifier letters and diacritics: the same ranges as in brand.css.
IPA = 'U+0250-036F,U+1D00-1DFF,U+A700-A71F'

FONTS = [
    ('Inter-Regular.ttf', TEXT), ('Inter-Medium.ttf', TEXT), ('Inter-SemiBold.ttf', TEXT),
    ('NotoSans-Regular.ttf', IPA), ('NotoSans-SemiBold.ttf', IPA),
    ('JetBrainsMonoNL-Regular.ttf', TEXT), ('JetBrainsMonoNL-Medium.ttf', TEXT),
    ('NotoSansMono-Regular.ttf', IPA),
]


def make(source, target, unicodes):
    options = ['--flavor=woff2', '--layout-features=*', f'--output-file={target}']
    options.append(f'--unicodes={unicodes}')
    subset.main([str(source)] + options)
    print(f'{target.name}: {target.stat().st_size // 1024} KB')


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    OUT.mkdir(parents=True, exist_ok=True)
    for name, unicodes in FONTS:
        make(ROOT / 'fonts' / name, OUT / name.replace('.ttf', '.woff2'), unicodes)
    make(pathlib.Path(sys.argv[1]), OUT / 'STIXTwoMath.woff2', 'U+0020-00FF,U+0300-036F,U+0370-03FF,U+2000-206F,U+2190-21FF,U+2200-22FF,U+2300-23FF,'
                                                               'U+27C0-27FF,U+2A00-2AFF,U+1D400-1D7FF,U+2100-214F')
    for license in ('Inter-OFL.txt', 'NotoSans-OFL.txt', 'JetBrainsMono-OFL.txt', 'NotoSansMono-OFL.txt'):
        shutil.copy(ROOT / 'fonts' / license, OUT)


if __name__ == '__main__':
    main()
