#!/usr/bin/env python3
"""
Checks the manual (docs/) against the application, and some rules of its style:

- every page and section that a Help button opens exists;
- no note, warning or tip has more than 60 words: what is longer belongs in the text;
- no title starts with a question word ("What...", "How..."): titles are noun phrases;
- every image has a text for readers who cannot see it;
- only the release notes speak of earlier versions.

    python3 tools/check_docs.py <folder of the built manual>

website/build.py runs it.
"""

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DOCS = ROOT / 'docs'
NOTE_WORDS = 60
HISTORY = re.compile(r'(earlier|previous|older)\s+versions?\s+of\s+Phonometrica|(?<!Praat \()\b(since|before)\s+version\s+\d|the\s+(old|new)\s+engine|\(The old|used\s+to\s+be\b', re.I)

QUESTION = re.compile(r'(What|Why|How|When|Where|Which|Who)\b')


def help_targets():
    """The pages opened by the application, as {target: source file}."""
    targets = {}
    for path in [*(ROOT / 'phon' / 'gui').rglob('*.cpp'), *(ROOT / 'phon' / 'gui').rglob('*.hpp')]:
        text = re.sub(r'//[^\n]*', '', path.read_text(encoding='utf-8', errors='replace'))
        calls = r'(?:showPage\(|setupDialog\([^;]*?|makeHelpButton\([^;]*?)QStringLiteral\("([^"]+)"\)'
        targets.update({t: path.name for t in re.findall(calls, text)})
    return targets


def check_help(built):
    for target, source in sorted(help_targets().items()):
        page, _, section = target.partition('#')
        file = built / f'{page}.html'
        if not file.is_file():
            yield f'{source}: Help opens {page}, which is not a page of the manual'
        elif section and f'id="{section}"' not in file.read_text(encoding='utf-8'):
            yield f'{source}: Help opens {target}, but the page has no such section'


def notes(lines):
    """(line number, kind, number of words) of each note."""
    for i, line in enumerate(lines):
        m = re.match(r'(\s*)\.\. (note|warning|tip|important|caution|attention|admonition)::(.*)', line)
        if not m:
            continue
        words, j = m[3].split(), i + 1
        while j < len(lines) and (not lines[j].strip() or len(lines[j]) - len(lines[j].lstrip()) > len(m[1])):
            words += lines[j].split()
            j += 1
        yield i + 1, m[2], len(words)


def check_images():
    """Pictures without a text for readers who cannot see them."""
    for path in sorted(DOCS.rglob("*.rst")):
        lines = [] if "_build" in path.parts else path.read_text(encoding="utf-8").split("\n")
        for i, line in enumerate(lines):
            if re.match(r"\s*\.\. (figure|image)::", line):
                options = []
                for after in lines[i + 1:]:
                    if not after.strip().startswith(":"):
                        break
                    options.append(after.strip())
                if not any(o.startswith(":alt:") for o in options):
                    yield f"{path.relative_to(ROOT)}:{i + 1}: an image without :alt:"


def titles(lines):
    """(line number, text) of the section titles, of the bold words that open a paragraph, and of the table headers."""
    header = False
    for i, line in enumerate(lines):
        if line.strip() and re.fullmatch(r'([=~^"*+-])\1{3,}', lines[i + 1] if i + 1 < len(lines) else ''):
            yield i + 1, line
        elif m := re.match(r'\s*(?:[-*] )*\*\*(.+)', line):
            yield i + 1, m[1]
        if re.match(r'\s*\.\. list-table::', line):
            header = None   # its first row comes next
        elif m := re.match(r'\s*(\* )?- (.*)', line):
            if m[1]:
                header = header is None
            if header:
                yield i + 1, m[2]
        elif line and not line[0].isspace():
            header = False


def check_text():
    for path in sorted(DOCS.rglob('*.rst')):
        if '_build' in path.parts or path.name == 'release-notes.rst':
            continue
        name, lines = path.relative_to(ROOT), path.read_text(encoding='utf-8').split('\n')
        for line, kind, words in notes(lines):
            if words > NOTE_WORDS:
                yield f'{name}:{line}: {kind} of {words} words (at most {NOTE_WORDS})'
        for line, title in titles(lines):
            if QUESTION.match(title):
                yield f'{name}:{line}: a title that starts with a question word: {title}'
        text = '\n'.join(lines)
        for m in HISTORY.finditer(text):
            yield f'{name}:{text.count(chr(10), 0, m.start()) + 1}: speaks of an earlier version: {" ".join(m[0].split())}'


def check_website():
    for path in sorted((ROOT / 'website' / 'pages').glob('*.html')):
        for m in re.finditer(r'<h\d[^>]*>\s*([^<]*)', path.read_text(encoding='utf-8')):
            if QUESTION.match(m[1]):
                yield f'{path.relative_to(ROOT)}: a title that starts with a question word: {m[1]}'


def check(built):
    return [*check_website(), *check_help(built), *check_images(), *check_text()]


if __name__ == '__main__':
    problems = check(pathlib.Path(sys.argv[1]))
    print('\n'.join(problems) or 'The manual is consistent with the application.')
    sys.exit(1 if problems else 0)
