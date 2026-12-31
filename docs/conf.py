#!/usr/bin/env python3
#
# Phonometrica documentation build configuration file.
#
# The same sources make the help installed with the application (the default) and the documentation of the website
# (sphinx-build -t website, run by website/build.py). They only differ by the header of the pages.
#

import re
import sys
from pathlib import Path

try:
    import furo
except ImportError:
    sys.exit('The documentation needs the Furo theme: pip install -r docs/requirements.txt, or the package furo on Debian and Ubuntu.')

HERE = Path(__file__).resolve().parent

sys.path.append(str(HERE / 'phon_lexer'))
sys.path.append(str(HERE / '_ext'))

extensions = [
    'sphinx.ext.ifconfig',
    'phon.lexer',
    'mathml',
    'overloads',
    'screenshot',
    'example_plot',
]

highlight_language = "phon"

templates_path = ['_templates']
source_suffix = '.rst'
root_doc = 'index'

project = 'Phonometrica'
copyright = '2019-2027 Julien Eychenne, 2019-2025 Léa Courdès-Murphy'
author = 'Julien Eychenne & Léa Courdès-Murphy'

# The version of the application, from CMakeLists.txt
cmake = (HERE.parent / 'CMakeLists.txt').read_text(encoding='utf-8')
major, minor, micro = (re.search(rf'set\(PHON_VERSION_{part} (\d+)\)', cmake)[1] for part in ('MAJOR', 'MINOR', 'MICRO'))
version = f'{major}.{minor}'
release = f'{major}.{minor}.{micro}'

language = 'en'
today_fmt = '%d %B %Y'
exclude_patterns = ['_build']

todo_include_todos = False


# -- HTML output ----------------------------------------------------------

website = tags.has('website')

html_theme = 'furo'
html_title = f'Phonometrica {release}'
html_static_path = ['_static']
html_css_files = ['brand.css', 'manual.css']
html_favicon = '_static/phonometrica.svg'
html_domain_indices = False
html_show_sourcelink = False
html_copy_source = False
html_math_renderer = 'mathml'
html_context = {'website': website}

if website:
    html_baseurl = 'https://www.phonometrica-ling.org/docs/'

pygments_style = 'a11y-light'
pygments_dark_style = 'a11y-dark'

# Furo's variables, from those of brand.css, which has a light and a dark value for each.
theme_variables = {
    'font-stack': 'var(--phon-sans)',
    'font-stack--monospace': 'var(--phon-mono)',
    'color-foreground-primary': 'var(--phon-text)',
    'color-foreground-secondary': 'var(--phon-text-2)',
    'color-foreground-muted': 'var(--phon-text-3)',
    'color-background-primary': 'var(--phon-surface)',
    'color-background-secondary': 'var(--phon-soft)',
    'color-background-hover': 'var(--phon-raised)',
    'color-background-border': 'var(--phon-border)',
    'color-brand-primary': 'var(--phon-link)',
    'color-brand-content': 'var(--phon-link)',
    'color-brand-visited': 'var(--phon-link)',
    'color-link-underline': 'var(--phon-border)',
    'color-sidebar-link-text--top-level': 'var(--phon-text-2)',
    'color-api-name': 'var(--phon-accent-ink)',
    'color-api-pre-name': 'var(--phon-accent-ink)',
    'color-highlight-on-target': 'var(--phon-accent-soft)',
    'color-highlighted-background': 'var(--phon-accent-soft)',
    'color-code-background': 'var(--phon-soft)',
    'color-admonition-title--note': 'var(--phon-link)',
    'color-admonition-title-background--note': 'var(--phon-raised)',
    'color-admonition-title--tip': 'var(--phon-link)',
    'color-admonition-title-background--tip': 'var(--phon-raised)',
    'color-admonition-title--important': 'var(--phon-accent-ink)',
    'color-admonition-title-background--important': 'var(--phon-accent-soft)',
    'color-admonition-title--warning': 'var(--phon-accent-ink)',
    'color-admonition-title-background--warning': 'var(--phon-accent-soft)',
    'color-admonition-title--attention': 'var(--phon-accent-ink)',
    'color-admonition-title-background--attention': 'var(--phon-accent-soft)',
}

html_theme_options = {
    # Furo only shows the block where page.html puts the header if there is an announcement.
    'announcement': 'header',
    'light_css_variables': theme_variables,
    'dark_css_variables': theme_variables,
    'top_of_page_buttons': [],
}
