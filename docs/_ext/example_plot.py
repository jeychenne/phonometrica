"""A plot of the gallery, with the script that draws it::

    .. example-plot:: vowel-chart
       :alt: What it shows, for readers who cannot see it

       An optional caption.

The picture is img/plots/<name>.webp, and the script is the part of plots/gallery.phon that begins with "# === <name>". Both
come from the same file: website/screenshots/capture.py runs it to draw the pictures."""

import re

from docutils import nodes
from docutils.parsers.rst import directives
from sphinx.util.docutils import SphinxDirective

SCRIPT = '/plots/gallery.phon'


def read_example(text, name):
    """The lines that create a plot, without the one that saves it."""
    match = re.search(rf'^# === {re.escape(name)}\n(.*?)(?=^# === |^print\(|\Z)', text, re.M | re.S)
    if not match:
        return None
    # {base} is the folder of the data (see capture.py).
    return re.sub(r'^draw\(.*\n', '', match[1], flags=re.M).strip().replace('{base}', '/home/ana/seoul')


class ExamplePlot(SphinxDirective):
    required_arguments = 1
    has_content = True
    option_spec = {'alt': directives.unchanged_required, 'width': directives.length_or_percentage_or_unitless}

    def run(self):
        name = self.arguments[0]
        if not self.options.get('alt'):
            raise self.error(f'The plot {name} needs an :alt: text.')
        script, path = self.env.relfn2path(SCRIPT)
        self.env.note_dependency(script)
        self.env.note_dependency(__file__)
        with open(path, encoding='utf-8') as file:
            code = read_example(file.read(), name)
        if not code:
            raise self.error(f'No plot "{name}" in {script}.')
        figure = nodes.figure(classes=['example-plot'])
        image = nodes.image(uri=f'/img/plots/{name}.webp', alt=self.options['alt'])
        image['width'] = self.options.get('width', '460px')
        figure += image
        if self.content:
            caption = nodes.caption()
            inline, messages = self.state.inline_text(' '.join(self.content), self.lineno)
            caption += inline
            figure += [caption, *messages]
        block = nodes.literal_block(code, code, language='phon')
        return [figure,
                nodes.raw('', '<details class="plot-script"><summary>Script</summary>', format='html'), block,
                nodes.raw('', '</details>', format='html')]


def setup(app):
    app.add_directive('example-plot', ExamplePlot)
    return {'parallel_read_safe': True, 'parallel_write_safe': True}
