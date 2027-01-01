#!/usr/bin/env python3
"""Extract from the manual the information that the script editor shows about the functions of the script API: the page of
each function, the options with their descriptions, and the fields of the objects.

    python3 tools/generate_api_manual.py           write phon/include/api_manual.hpp
    python3 tools/generate_api_manual.py --check   fail if this file is not up to date (test api_manual)

Run it after modifying a function, an option or a field in docs/scripting/api. The descriptions of the functions are in
phon/include/function_declarations.hpp, and phon/application/api_index.cpp puts everything together."""

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUTPUT = ROOT / 'phon/include/api_manual.hpp'

# The class described by the tables of fields of a page: those without a header, under the title "Fields", and the others.
FIELD_CLASSES = {
    'annotation': ('Annotation', None), 'concordance': (None, 'QueryMatch'), 'dataset': ('DataTable', None),
    'document': ('Document', None), 'plotting': ('Plot', None), 'sound': ('Sound', 'Spectrum'), 'statistics': (None, 'Model'),
}

# Functions whose options are described with those of another one ("the three functions have the following options").
SHARED_OPTIONS = {
    'get_pitch': 'get_pitch_contour', 'get_mean_pitch': 'get_pitch_contour',
    'get_formants': 'get_formant_track', 'get_mean_formants': 'get_formant_track',
    'get_intensity': 'get_intensity_contour', 'get_mean_intensity': 'get_intensity_contour',
    'get_h1h2': 'get_h1h2_corrected', 'get_mean_h1h2': 'get_mean_h1h2_corrected', 'get_missing_words': 'align',
}

# Functions that are not described with a directive, or not on a page of the API.
OTHER_PAGES = {
    'print': 'scripting/tutorial/language', 'assert': 'scripting/tutorial/errors#signaling-errors',
    'add_command': 'scripting/plugins#commands-added-by-a-script',
    'get_plugin_directory': 'scripting/plugins', 'get_plugin_resource': 'scripting/plugins',
    'get_plugin_version': 'scripting/plugins', 'get_script_directory': 'scripting/api/system',
    'get_config_path': 'scripting/api/system',
    'get_settings_directory': 'scripting/api/system',
}


def plain(text):
    """Turn reStructuredText into plain text, with `code` between single quotes."""
    text = re.sub(r'\s+', ' ', text.strip())
    text = re.sub(r':func:`~?([^`<]*)`', r'``\1()``', text)
    text = re.sub(r':\w+:`([^`<]*?)\s*<[^`>]*>`', r'\1', text)
    text = re.sub(r'\s*\(see :\w+:`[^`]*`(?:,? and :\w+:`[^`]*`)*\)', '', text)
    text = re.sub(r'\s*\[[A-Z]+\d{4}\w?\]_', '', text)
    text = re.sub(r':\w+:`([^`]*)`', r'\1', text)
    text = text.replace('``', '`').replace('\\ ', '').replace('\\*', '\u2217')
    text = re.sub(r'(?<![\w*])\*{1,2}([^*]+)\*{1,2}(?![\w*])', r'\1', text)
    return text.replace('\u2217', '*')


def tables(text):
    """The rows (first cell, last cell) of the list tables of a text, with a flag that tells if the first row is a header."""
    for m in re.finditer(r'^( *)\.\. list-table::.*\n((?:\1 +:.*\n)*)\s*\n((?:(?:\1 +.*)?\n)+)', text, re.M):
        rows = []
        for row in re.split(r'^ *\* - ', m[3], flags=re.M)[1:]:
            cells = re.split(r'\n +- ', row)
            rows.append((cells[0], cells[-1]))
        yield ':header-rows:' in m[2], rows


def names(cell):
    return re.findall(r'``([A-Za-z_]\w*)``', cell)


def first_type(signature):
    m = re.search(r'\((?:ref )?\w+ as (\w+)', signature)
    return m[1] if m else ''


def parse(page, text, functions, options, fields):
    title_fields = re.search(r'^Fields\n([-~=])\1+\n(.*?)(?=^\S[^\n]*\n([-~=])\3{3,}\n|\Z)', text, re.M | re.S)
    plain_class, header_class = FIELD_CLASSES.get(page, (None, None))
    if title_fields and plain_class:
        for header, rows in tables(title_fields[2]):
            for cell, description in rows:
                fields += [(plain_class, name, plain(description)) for name in names(cell)]
    if page == 'regex':
        for header, rows in tables(text):
            for cell, description in rows if not header else []:
                fields += [('Match', name, plain(description)) for name in names(cell)]
    for header, rows in tables(text):
        if header and header_class and rows[0][0].strip() == 'Field':
            for cell, description in rows[1:]:
                fields += [(header_class, name, plain(description)) for name in names(cell)]

    directive = re.compile(r'^\.\. function:: (.*(?:\n {4,}\S.*)*)\n', re.M)
    found = list(directive.finditer(text))
    previous = []
    for i, m in enumerate(found):
        signatures = [s.strip() for s in m[1].split('\n')]
        block = text[m.end():found[i + 1].start() if i + 1 < len(found) else len(text)]
        group = []
        for s in signatures:
            name = re.match(r'\w+', s)[0]
            functions.append((name, first_type(s), f'scripting/api/{page}#{name}'))
            if 'options' in s and name not in group:
                group.append(name)
        if group:
            read_options(group, block, options, previous)
            previous = group


def read_options(group, block, options, previous):
    result = {}
    same = re.search(r'options(?: and the \w+)? are (?:those of|the same as for) :func:`(\w+)`', block)
    if same:
        result.update(options.get(same[1], {}))
    elif 'options are the same as above' in block:
        result.update(options.get(previous[0], {}))
    for header, rows in tables(block):
        if header and rows[0][0].strip() in ('Option', 'Method or option'):
            for cell, description in rows[1:]:
                for name in names(cell):
                    result.setdefault(name, plain(description))
    prose = re.sub(r'^( +|\.\. ).*\n', '\n', block, flags=re.M)
    for paragraph in re.split(r'\n\s*\n', prose):
        for sentence in re.split(r'(?<=[.:]) (?=[A-Z])', re.sub(r'\s+', ' ', paragraph)):
            for m in re.finditer(r'options?(?: is| are)? ((?:``\w+``(?: = \S+)?(?: \([^)]*\))?(?:, and |, | and | or )?)+)', sentence):
                for name in names(m[1]):
                    result.setdefault(name, plain(sentence).rstrip(':'))
            if re.search(r'\boptions?\b', sentence) or re.match(r'^With ``', sentence):
                for name in re.findall(r'``(\w+) = [^`]+``|, and ``(\w+)`` the ', sentence):
                    name = name[0] or name[1]
                    result.setdefault(name, plain(sentence).rstrip(':'))
    for name in group:
        options.setdefault(name, {})
        for key, value in result.items():
            options[name].setdefault(key, value)


def quoted(text):
    return '"' + text.replace('\\', '\\\\').replace('"', '\\"') + '"'


def generate():
    functions, options, fields = [], {}, []
    for path in sorted((ROOT / 'docs/scripting/api').glob('*.rst')):
        parse(path.stem, path.read_text(encoding='utf-8'), functions, options, fields)
    for name, source in SHARED_OPTIONS.items():
        for key, value in options[source].items():
            options.setdefault(name, {}).setdefault(key, value)

    # The simple functions are only listed in tables.
    known = {f[0] for f in functions}
    for page in ('math', 'sound'):
        text = (ROOT / f'docs/scripting/api/{page}.rst').read_text(encoding='utf-8')
        for header, rows in tables(text):
            if header and rows[0][0].strip() in ('Function', 'Functions'):
                for cell, _ in rows[1:]:
                    for name in re.findall(r'``(\w+)\(', cell):
                        if name not in known:
                            known.add(name)
                            section = '#conversion-of-frequencies' if page == 'sound' else ''
                            functions.append((name, '', f'scripting/api/{page}{section}'))
    functions += [(name, '', page) for name, page in OTHER_PAGES.items() if name not in known]

    out = ['// Phonometrica — places of the manual where the script functions are described.',
           '// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).',
           '// Generated from the manual by tools/generate_api_manual.py: do not edit.', '',
           '#ifndef PHONOMETRICA_API_MANUAL_HPP', '#define PHONOMETRICA_API_MANUAL_HPP', '',
           '// The place where a function is described, and the type of the first parameter of the version described there.',
           'static const struct { const char *name, *type, *page; } api_manual_pages[] = {']
    seen = set()
    for f in functions:
        if f not in seen:
            seen.add(f)
            out.append('\t{ ' + ', '.join(quoted(x) for x in f) + ' },')
    out += ['};', '', '// The options of the functions.',
            'static const struct { const char *function, *name, *description; } api_manual_options[] = {']
    for name in sorted(options):
        for key, value in options[name].items():
            out.append('\t{ ' + ', '.join(quoted(x) for x in (name, key, value)) + ' },')
    out += ['};', '', '// The fields of the objects.',
            'static const struct { const char *type, *name, *description; } api_manual_fields[] = {']
    for f in fields:
        out.append('\t{ ' + ', '.join(quoted(x) for x in f) + ' },')
    out += ['};', '', '#endif // PHONOMETRICA_API_MANUAL_HPP', '']
    return '\n'.join(out)


def main():
    text = generate()
    if '--check' in sys.argv:
        if not OUTPUT.exists() or OUTPUT.read_text(encoding='utf-8') != text:
            sys.exit(f'{OUTPUT.relative_to(ROOT)} does not match the manual: run python3 tools/generate_api_manual.py')
        return
    OUTPUT.write_text(text, encoding='utf-8')


if __name__ == '__main__':
    main()
