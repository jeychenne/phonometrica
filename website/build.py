#!/usr/bin/env python3
"""
Builds the website (https://www.phonometrica-ling.org) in website/_site, ready to upload to the root of the server.

    python3 website/build.py                   the pages and the manual
    python3 website/build.py --check-release   also check that the installers of release.toml are on GitHub

To look at the result: python3 -m http.server -d website/_site, then http://localhost:8000. The pages are the templates
of website/pages; the manual comes from docs/. Needs the packages of docs/requirements.txt (Jinja comes with Sphinx).
"""

import argparse
import html.parser
import pathlib
import re
import shutil
import subprocess
import sys
import tomllib
import urllib.error
import urllib.parse
import urllib.request

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'tools'))

import check_docs
import furo
import jinja2
from markupsafe import Markup

HERE = pathlib.Path(__file__).resolve().parent
DOCS = HERE.parent / 'docs'
ICONS = HERE.parent / 'icons'
SITE = HERE / '_site'
CACHE = HERE / '_cache'

URL = 'https://www.phonometrica-ling.org/'
GITHUB = 'https://github.com/jeychenne/phonometrica'

# Page: (entry of the menu, description for search engines)
PAGES = {
    'index.html': ('home', 'Phonometrica is a free application for Windows, macOS and Linux to manage, annotate, query and '
                           'analyze speech corpora. Recordings are processed on your own computer and never uploaded.'),
    'features.html': ('features', 'Corpus management, annotation, speech tools, acoustic queries, statistics and scripting in Phonometrica.'),
    'download.html': ('download', 'Download Phonometrica for Windows, macOS and Linux.'),
    'cite.html': ('cite', 'How to cite Phonometrica in your publications.'),
    '404.html': ('', 'Page not found.'),
}


# Icons that the application does not have: their shapes, in a square of 24.
SITE_ICONS = {
    'download': '<path d="M12 3v12m-5-5 5 5 5-5M4 16v4h16v-4"/>',
    'laptop': '<rect x="4" y="4" width="16" height="12" rx="2"/><path d="M2 20h20"/>',
    'processor': '<rect x="5" y="5" width="14" height="14" rx="2"/><rect x="9.5" y="9.5" width="5" height="5"/>'
                 '<path d="M9 2v3M15 2v3M9 19v3M15 19v3M2 9h3M2 15h3M19 9h3M19 15h3"/>',
    'no-account': '<circle cx="10" cy="8" r="4"/><path d="M3 21v-1a6 6 0 0 1 6-6h2a6 6 0 0 1 3 .8M16 16l5 5M21 16l-5 5"/>',
    'offline': '<path d="M2 2l20 20M12 20h.01M8.5 16.4a5 5 0 0 1 7 0M5 12.9a10 10 0 0 1 5.2-2.7M19 12.9a10 10 0 0 0-2-1.5M2 8.8a15 15 0 0 1 '
               '4.2-2.6M22 8.8a15 15 0 0 0-11.3-3.8"/>',
}


def icon(name):
    """An icon of the application (icons/) or one that it does not have, inline so that it takes the color of the text."""
    if name in SITE_ICONS:
        svg = '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" ' \
              f'stroke-linejoin="round">{SITE_ICONS[name]}</svg>'
    else:
        svg = (ICONS / f'{name}.svg').read_text(encoding='utf-8')
        svg = re.sub(r'<\?xml.*?\?>|<!--.*?-->', '', svg, flags=re.S).strip()
    return Markup(svg.replace('<svg', '<svg aria-hidden="true"', 1))


def build_pages(release):
    loader = jinja2.FileSystemLoader([HERE / 'pages', DOCS / '_templates'])
    env = jinja2.Environment(loader=loader, autoescape=True, undefined=jinja2.StrictUndefined, trim_blocks=True, lstrip_blocks=True)
    # The sun and moon of the theme button, which the manual takes from Furo.
    icons = (pathlib.Path(furo.__file__).parent / 'theme' / 'furo' / 'partials' / 'icons.html').read_text(encoding='utf-8')
    icons = re.sub(r'\{#.*?#\}', '', icons, flags=re.S)
    env.globals.update(icon=icon, release=release, github=GITHUB, url=URL, furo_icons=Markup(icons))
    for page, (section, description) in PAGES.items():
        # The server shows 404.html at the address that was asked for, which can be in any folder.
        root = '/' if page == '404.html' else ''
        text = env.get_template(page).render(page=page, section=section, description=description, site_root=root, manual_root=root + 'docs/')
        (SITE / page).write_text(text, encoding='utf-8')


def copy_screenshots():
    """The screenshots that the pages show, from those of the manual."""
    folder = SITE / 'assets' / 'img'
    folder.mkdir(exist_ok=True)
    text = ''.join(p.read_text(encoding='utf-8') for p in SITE.glob('*.html'))
    for name in sorted(set(re.findall(r'assets/img/([\w-]+\.webp)', text))):
        shutil.copy(DOCS / 'img' / 'ui' / name, folder)


def build_manual():
    subprocess.run([sys.executable, '-m', 'sphinx', '-q', '-W', '--keep-going', '-b', 'html', '-t', 'website', '-d', CACHE / 'doctrees', DOCS, SITE / 'docs'],
                   check=True)
    # Files that only Sphinx uses
    for name in ('.buildinfo', '.buildinfo.bak'):
        (SITE / 'docs' / name).unlink(missing_ok=True)


def write_sitemap():
    pages = [p.relative_to(SITE).as_posix() for p in sorted(SITE.rglob('*.html'))]
    pages = [p for p in pages if p not in ('404.html', 'docs/search.html', 'docs/genindex.html')]
    urls = ''.join(f'<url><loc>{URL}{re.sub("^index.html$", "", p)}</loc></url>\n' for p in pages)
    (SITE / 'sitemap.xml').write_text('<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'
                                      f'{urls}</urlset>\n', encoding='utf-8')
    (SITE / 'robots.txt').write_text(f'User-agent: *\nAllow: /\nSitemap: {URL}sitemap.xml\n', encoding='utf-8')


class Links(html.parser.HTMLParser):
    def __init__(self, text):
        super().__init__()
        self.ids, self.targets = set(), []
        self.feed(text)

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if attrs.get('id'):
            self.ids.add(attrs['id'])
        for name in ('href', 'src'):
            if attrs.get(name) and not (tag == 'link' and attrs.get('rel') == 'canonical'):
                self.targets.append(attrs[name])


def check_links():
    """The links between the pages that lead nowhere, as messages."""
    pages = {p: Links(p.read_text(encoding='utf-8')) for p in SITE.rglob('*.html')}
    broken = []
    for page, links in pages.items():
        for target in links.targets:
            parts = urllib.parse.urlsplit(target)
            if parts.scheme or parts.netloc:
                continue
            path = urllib.parse.unquote(parts.path)
            file = page if not path else (SITE / path.lstrip('/') if path.startswith('/') else page.parent / path).resolve()
            if not file.is_file():
                broken.append(f'{page.relative_to(SITE)}: no file {target}')
            elif parts.fragment and file in pages and not parts.fragment.startswith('svg-') \
                    and urllib.parse.unquote(parts.fragment) not in pages[file].ids:
                broken.append(f'{page.relative_to(SITE)}: no section {target}')
    return broken


def check_release(release):
    """The installers of release.toml that are not on GitHub, as messages."""
    missing = []
    for f in release['files']:
        address = f'{GITHUB}/releases/download/v{release["version"]}/{f["file"]}'
        try:
            urllib.request.urlopen(urllib.request.Request(address, method='HEAD'), timeout=30).close()
        except urllib.error.HTTPError as e:
            missing.append(f'{address}: {e.code}')
    return missing


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--check-release', action='store_true', help='check that the installers are on GitHub')
    args = parser.parse_args()

    release = tomllib.loads((HERE / 'release.toml').read_text(encoding='utf-8'))
    shutil.rmtree(SITE, ignore_errors=True)
    SITE.mkdir()
    build_manual()
    build_pages(release)
    shutil.copytree(HERE / 'assets', SITE / 'assets')
    copy_screenshots()
    shutil.copy(HERE / '.htaccess', SITE)
    write_sitemap()

    problems = check_links() + check_docs.check(SITE / 'docs')
    if args.check_release:
        problems += check_release(release)
    for problem in problems:
        print(problem, file=sys.stderr)
    size = sum(f.stat().st_size for f in SITE.rglob('*') if f.is_file())
    print(f'{SITE}: {size / 1e6:.1f} MB')
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
