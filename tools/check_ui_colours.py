#!/usr/bin/env python3
"""Check that GUI code takes its colours from the theme (phon/gui/theme/README.md, section 9).

Fails when:
  * setStyleSheet() is called outside phon/gui/theme/ (variants go in the generated stylesheet instead);
  * a file outside phon/gui/theme/ uses more colour literals (QColor("#..."), QColor(r, g, b), Qt::red, ...)
    than its entry in BASELINE allows.

BASELINE may list files that temporarily keep some colour literals; the check also fails if a file uses fewer
literals than its entry, so the list stays accurate.

Usage: check_ui_colours.py [source root]   (defaults to the repository containing this script)
"""

import pathlib
import re
import sys

# Files still allowed some colour literals while they wait for migration. Empty since phase 4: every colour comes
# from the theme. Add an entry only temporarily, with the reason in a comment.
BASELINE = {}

NAMED = ("black|white|gray|darkGray|lightGray|red|darkRed|green|darkGreen|blue|darkBlue|"
         "cyan|darkCyan|magenta|darkMagenta|yellow|darkYellow")
COLOUR_LITERAL = re.compile(r'QColor\(\s*(?:["\d]|Qt::)|\bQt::(?:%s)\b' % NAMED)
STYLESHEET = re.compile(r'\bsetStyleSheet\s*\(')


def main() -> int:
    root = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).resolve().parent.parent
    gui = root / "phon" / "gui"
    errors = []

    for path in sorted(gui.rglob("*")):
        if path.suffix not in (".cpp", ".hpp") or "theme" in path.relative_to(gui).parts:
            continue
        rel = path.relative_to(root).as_posix()
        text = path.read_text(encoding="utf-8", errors="replace")

        for lineno, line in enumerate(text.splitlines(), 1):
            if STYLESHEET.search(line):
                errors.append(f"{rel}:{lineno}: setStyleSheet() outside phon/gui/theme/; "
                              f"style it in the generated stylesheet (theme_qss.cpp) instead")

        count = len(COLOUR_LITERAL.findall(text))
        allowed = BASELINE.get(rel, 0)
        if count > allowed:
            errors.append(f"{rel}: {count} colour literal(s), {allowed} allowed; use Theme::color(ThemeRole::...)")
        elif count < allowed:
            errors.append(f"{rel}: {count} colour literal(s), baseline says {allowed}; "
                          f"lower its entry in tools/check_ui_colours.py")

    for message in errors:
        print(message)
    if not errors:
        print("UI colour check passed")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
