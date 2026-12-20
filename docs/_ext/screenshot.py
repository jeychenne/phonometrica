"""A picture of the application, small, which opens at full size::

    .. screenshot:: stat-summary
       :alt: What it shows, for readers who cannot see it

       An optional caption.

The pictures are img/ui/<name>-light.webp and img/ui/<name>-dark.webp, made by website/screenshots/capture.py: the page
shows the one of its theme."""

from pathlib import Path

from docutils import nodes
from docutils.parsers.rst import directives
from sphinx.util.docutils import SphinxDirective

# The pictures have two pixels for one of the interface. A small dialog is shown as it is, a larger one reduced, and a
# window at most this wide.
SMALL = 320
WIDEST = 560
SCALE = 0.65


def picture_size(path):
    """Width and height of a lossy WebP image, as capture.py writes them."""
    header = Path(path).read_bytes()[:30]
    if header[8:16] != b'WEBPVP8 ':
        raise ValueError(f'{path} is not a simple WebP image')
    return tuple(int.from_bytes(header[i:i + 2], 'little') & 0x3fff for i in (26, 28))


class picture(nodes.General, nodes.Element):
    """One theme of a screenshot. Its child is the image, which Sphinx copies."""


class Screenshot(SphinxDirective):
    required_arguments = 1
    has_content = True
    option_spec = {'alt': directives.unchanged_required, 'name': directives.unchanged}

    def run(self):
        if not self.options.get('alt'):
            raise self.error(f'The screenshot {self.arguments[0]} needs an :alt: text.')
        figure = nodes.figure(classes=['screenshot'])
        self.add_name(figure)
        for theme in ('light', 'dark'):
            uri, path = self.env.relfn2path(f'/img/ui/{self.arguments[0]}-{theme}.webp')
            self.env.note_dependency(uri)
            if not Path(path).is_file():
                raise self.error(f'No screenshot {uri}: see website/screenshots/capture.py.')
            width, height = picture_size(path)
            node = picture(theme=theme, width=width, height=height)
            node += nodes.image(uri='/' + uri, alt=self.options['alt'], candidates={'*': uri})
            figure += node
        if self.content:
            caption = nodes.caption()
            inline, messages = self.state.inline_text(' '.join(self.content), self.lineno)
            caption += inline
            figure += [caption, *messages]
        return [figure]


def visit_picture(self, node):
    image = node[0]
    address = f'{self.builder.imgpath}/{self.builder.images[image["uri"]]}'
    natural = node['width'] // 2
    width = min(natural, WIDEST, max(SMALL, round(natural * SCALE)))
    self.body.append(
        f'<a class="only-{node["theme"]}" href="{address}" data-full><img src="{address}" alt="{self.attval(image["alt"])}" '
        f'width="{node["width"]}" height="{node["height"]}" style="width: {width}px" loading="lazy"></a>')
    raise nodes.SkipNode


def setup(app):
    app.add_node(picture, html=(visit_picture, None))
    app.add_directive('screenshot', Screenshot)
    return {'parallel_read_safe': True, 'parallel_write_safe': True}
