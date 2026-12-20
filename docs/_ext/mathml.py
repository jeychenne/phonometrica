"""
Writes the formulas of the manual as MathML, which browsers display without JavaScript.

The manual is also the help installed with the application, so formulas must not depend on a script loaded from the
internet, as they do with Sphinx's default renderer (MathJax). The conversion is done by docutils; the math font is
docs/_static/fonts/STIXTwoMath.woff2 (see manual.css).
"""

import html
import re
import xml.etree.ElementTree as ET

from docutils import nodes
from sphinx.errors import ExtensionError
from sphinx.util import logging

try:
    from docutils.utils.math.latex2mathml import tex2mathml
except ImportError as e:
    raise ExtensionError("The manual needs docutils 0.21 or later (pip install -U docutils)") from e

logger = logging.getLogger(__name__)

# An accent and what it covers: \hat\mu, \hat{\mu}, \overline{y - o}
ACCENT = re.compile(r'\\(hat|bar|tilde|overline|widehat)\s*(\{(?:[^{}]|\{[^{}]*\})*\}|\\[A-Za-z]+|[A-Za-z])')
# \frac12 and \tfrac12
SHORT_FRACTION = re.compile(r'\\(t|d)?frac\s*(\d)\s*(\d)')

ACCENT_SIGNS = set('ˆ^ˉ¯˜~‾_')
MATHML = 'http://www.w3.org/1998/Math/MathML'
ET.register_namespace('', MATHML)


def fix_indices(math):
    """docutils puts the index of \\hat\\mu_i under the letter: put it beside the letter and its accent."""
    # XML does not know the named characters of HTML, such as &ApplyFunction; after \\log.
    math = re.sub(r'&(?!amp;|lt;|gt;|quot;|apos;|#)\w+;', lambda m: html.unescape(m[0]), math)
    root = ET.fromstring(math)
    for e in root.iter(f'{{{MATHML}}}munderover'):
        base, index, accent = e
        if (accent.text or '').strip() in ACCENT_SIGNS and accent.tag.endswith('}mo'):
            for child in (base, index, accent):
                e.remove(child)
            e.tag = f'{{{MATHML}}}msub'
            cover = ET.SubElement(e, f'{{{MATHML}}}mover')
            cover.extend([base, accent])
            e.append(index)
    return ET.tostring(root, encoding='unicode')


def convert(tex, block):
    # Brace a letter and its accent.
    tex = ACCENT.sub(lambda m: '{\\' + m[1] + (m[2] if m[2][0] == '{' else '{' + m[2] + '}') + '}', tex)
    # docutils reads \frac12 as 12 over what follows.
    tex = SHORT_FRACTION.sub(lambda m: rf"\{m[1] or ''}frac{{{m[2]}}}{{{m[3]}}}", tex)
    return fix_indices(tex2mathml(tex, as_block=block))


def render(node, block):
    tex = node.astext()
    try:
        return convert(tex, block)
    except Exception as e:
        logger.warning('Cannot convert the formula %r to MathML: %s', tex, e, location=node)
        return '<code>' + nodes.unescape(tex) + '</code>'


def visit_math(self, node):
    self.body.append(render(node, False))
    raise nodes.SkipNode


def visit_math_block(self, node):
    self.body.append(self.starttag(node, 'div', CLASS='math'))
    self.body.append(render(node, True))
    self.body.append('</div>\n')
    raise nodes.SkipNode


def setup(app):
    app.add_html_math_renderer('mathml', (visit_math, None), (visit_math_block, None))
    return {'parallel_read_safe': True, 'parallel_write_safe': True}
