"""
The scenes of the screenshots, used by capture.py.

    open        the file to show, in the demo project
    select      layer (from 0), start, end: the event to select, and the part of the file to show
    script      a script run at startup, instead of opening the project
    run         a script opened in a script view, with a 'click Run' step
    size        of the window, 1180x780 by default
    inspector   width of the inspector, 300 by default
    corpus      False to leave the sounds and the annotations out, so that they are missing
    steps       what to do before the picture (see phon/gui/ui_steps.hpp)
    shot        what to picture: window (default), dialog, or the name or class of a part of the window

{base} stands for the folder of the demo project.
"""

# The website shows its images in one frame: they all have this size.
WEBSITE = '1562x982'

WORD = dict(open='Corpus/s11m25f1.TextGrid', select='1,73.07,73.9')
CLOSE_PANELS = ['click Show or hide the project panel', 'action Utilities', 'action Inspector']
SEARCH = ['type Query name=Long vowels', 'type Layer=phoneme', 'choose Search operator=matches', 'type Search text or pattern...=^(aa|ee|ii)$']


def view(file, name, *steps, **options):
    """A view alone, without the panels of the window."""
    return dict(open=file, steps=CLOSE_PANELS + ['wait 800', *steps], shot=name, **options)


DURATIONS = 'Seoul durations.phon-project'
DETACH = ['wait 1000', 'click Detach', 'wait 1000', 'size 720x460', 'wait 500']   # a plot at a readable size


def analysis(file, *steps, **options):
    return view(file, 'AnalysisView', *steps, **{'size': '1180x860', **options})


def dialog(action, *steps, **options):
    return dict(steps=['action ' + action, 'wait 1000', *steps], shot='dialog', **options)


def script_dialog(*items, **options):
    """A dialog made by a script, as in docs/scripting/tutorial/user_dialogs.rst."""
    settings = ', '.join(f'"{k}": {v}' for k, v in {'title': '"My dialog"', 'width': 300, **options}.items())
    return dict(steps=['click Run', 'wait 800'], shot='dialog', run='create_dialog({' + settings + ', "items": [\n' + ',\n'.join(items) + ']})')


BUTTONS = ['{"type": "button", "label": "button 1"}', '{"type": "button", "label": "button 2"}']


def container(*items):
    return '{"type": "container", "items": [' + ', '.join(items) + ']}'


SCENES = {
    # Website and manual
    'annotation': dict(WORD, size=WEBSITE, inspector='288', steps=['action Utilities', 'wait 2500']),
    'concordance': dict(open='Vowels.phon-conc', size=WEBSITE, inspector='230', steps=['action Utilities', 'wait 1500']),
    'analysis': dict(open='Vowel height.phon-analysis', size=WEBSITE, steps=['action Utilities', 'action Inspector', 'wait 1500']),
    'vowels': dict(size=WEBSITE, steps=['action Utilities', 'action Inspector', 'wait 1500'], script='''
phon.project.load("{base}/Seoul vowels.phon-project")
var conc = get_concordance("{base}/Vowels.phon-conc")
var long = filter(conc, "Speaker == 's11' and 'Duration (ms)' > 70", label = "Vowels of s11")
view(plot("F1 ~ F2", long, "formant", group = "Vowel", means = true, ellipses = true, level = 0.68, xlim = [2800, 500], ylim = [1000, 150]))
'''),

    # Start here
    'start': dict(steps=CLOSE_PANELS + ['tab Start', 'wait 800'], size='1100x620'),
    'missing-files': dialog('Locate missing files...', corpus=False),
    'command-palette': dict(open='Vowels.phon-conc', steps=['action Command palette...', 'wait 600', 'type paletteInput=formant', 'wait 600']),
    'inspector-selection': dict(WORD, steps=['wait 1500', 'click Selection', 'wait 500'], shot='InfoDock', size='1180x600'),
    'inspector-file': dict(WORD, steps=['wait 1500', 'click File', 'wait 500'], shot='InfoDock', size='1180x620'),
    'inspector-signal': dict(WORD, steps=['wait 1500', 'click Signal', 'wait 500'], shot='InfoDock'),
    'preferences': dialog('Preferences...'),

    # Sound and annotation
    'sound': dict(steps=CLOSE_PANELS + ['wait 800', 'action Formants', 'wait 2500'], shot='SoundView', size='1180x860', script='''
phon.project.load("{base}/Seoul vowels.phon-project")
view(get_sound("{base}/Corpus/s11m25f1.flac"), t1 = 73.03, t2 = 74.16)
'''),
    'layer-dialog': dict(WORD, steps=['wait 1500', 'action Add new layer...', 'wait 800'], shot='dialog'),
    'figure-dialog': dict(WORD, steps=['wait 1500', 'action Export figure...', 'wait 1500'], shot='dialog'),
    'process-sound': dialog('Resample...', 'type File:=Corpus/s03m15m1_16k.wav'),

    # Speech tools
    'find-silences': dialog('Find silences...', 'size 564x500'),
    'transcribe': dialog('Transcribe audio...', 'size 620x700'),
    'phonetize': dialog('Phonetize transcriptions...', 'type Your entries:=~/.config/phonometrica/pronunciations.dict', 'size 560x910'),
    'align': dialog('Align transcriptions...', 'type Your entries:=~/.config/phonometrica/pronunciations.dict', 'size 640x1200'),
    'tag': dialog('Tag transcriptions...', 'size 560x800'),
    'anonymize': dialog('Anonymize...'),

    # Queries and data
    'query-text': dialog('Find in annotations...', *SEARCH, 'size 1000x640'),
    'query-formants': dialog('Measure formants...', *SEARCH, 'click Semi-parametric (automatic)', 'size 1000x760'),
    'query-pitch': dialog('Measure pitch...', *SEARCH),
    'query-voice': dialog('Measure voice quality...', *SEARCH),
    'query-shape': dialog('Measure spectral shape...', *SEARCH),
    'query-intensity': dialog('Measure intensity...', *SEARCH),
    'protocol-builder': dialog('Build coding protocol...', 'click Load...', 'wait 500', 'action Schwa coding', 'wait 600', 'select Position',
                               r'type Type or paste sample codings here, one per line.=1412\n0122\n1311\n2112\n0424\n1611', 'size 1100x640'),
    'dataset': view('Long vowels.csv', 'DatasetView'),
    'transform': dict(open='Vowels.phon-conc', steps=['wait 1000', 'action Formula column...', 'wait 800', 'choose F1', 'type e.g. log(x), bark(x), x/1000, st(x, 200)=bark(x)',
                                                         'type New column name:=F1 (Bark)', 'wait 600', 'size 480x460'], shot='dialog'),
    'normalize': dict(open='Vowels.phon-conc', steps=['wait 1000', 'action Normalize vowels...', 'wait 800', 'check F1|F2|F3', 'choose Speaker column:=Speaker'], shot='dialog'),
    'note': view('Corpus notes.md', 'NoteView'),
    'script': dict(open='Vowel lengths.phon', steps=['action Inspector', 'wait 800', 'click Run', 'wait 1500'], size='1180x860'),

    # Statistics
    'stat-summary': analysis('Vowel height.phon-analysis'),
    'stat-comparison': analysis('Vowel height.phon-analysis', 'click Compare…', 'wait 2500', 'tab Comparison'),
    'stat-posthoc': analysis('Vowel height.phon-analysis', 'tab Post-hoc', 'wait 1500'),
    'stat-diagnostics': analysis('Vowel duration.phon-analysis', 'tab Diagnostics', 'choose Plot=Scaled Residuals Q-Q', 'wait 4000', project=DURATIONS),
    'stat-residuals': dict(analysis('Vowel duration.phon-analysis', 'tab Diagnostics', *DETACH, project=DURATIONS), shot='PlotWidget'),
    'stat-residual-acf': dict(analysis('Formant tracks.phon-analysis', 'tab Diagnostics', 'choose Plot=Residual ACF', *DETACH), shot='PlotWidget'),
    'stat-effects': analysis('Vowel height.phon-analysis', 'tab Effects', 'wait 1500'),
    'stat-explore': analysis('Vowel height.phon-analysis', 'tab Explore', 'choose Plot=Boxplot', 'choose X=Vowel', 'choose Y=F1', 'wait 1500'),
    'stat-gam': analysis('Formant tracks.phon-analysis', 'tab Effects', 'choose Effect of=Time', 'wait 1500'),
    'stat-bayesian': analysis('Bayesian.phon-analysis'),
    'stat-ppc': analysis('Bayesian.phon-analysis', 'tab Diagnostics', 'choose Plot=Posterior Predictive Check', 'wait 3000'),

    # Dialogs made by scripts
    'dialog-basic': script_dialog('{"type": "label", "text": "My first label"}', height=100, yes_no='true'),
    'dialog-label': script_dialog('{"type": "label", "text": "This is a label"}'),
    'dialog-button': script_dialog('{"type": "button", "label": "test", "position": "left"}'),
    'dialog-file-selector': script_dialog('{"type": "file_selector", "name": "path", "title": "Select text file...", "default": "output.txt"}'),
    'dialog-field': script_dialog('{"type": "field", "name": "field1", "default": "some default text"}'),
    'dialog-check-box': script_dialog('{"type": "check_box", "name": "overwrite", "text": "Overwrite file if it exists", "default": true}'),
    'dialog-check-list': script_dialog('{"type": "check_list", "name": "annotations", "values": ["s03m15m1.TextGrid", "s06f18m1.TextGrid", '
                                       '"s08f16m1.TextGrid", "s11m25f1.TextGrid"]}'),
    'dialog-radio-buttons': script_dialog('{"type": "radio_buttons", "name": "tough_choice", "values": ["blue pill", "red pill"], '
                                          '"title": "Tough choice", "default": 1}'),
    'dialog-combo-box': script_dialog('{"type": "combo_box", "name": "choice", "values": ["blue pill", "red pill"], "default": 2}'),
    'dialog-container': script_dialog(container(*BUTTONS)),
    'dialog-stretch': script_dialog(container(*BUTTONS, '{"type": "stretch"}')),
    'dialog-spacing': script_dialog(container(BUTTONS[0], '{"type": "spacing", "size": 20}', BUTTONS[1], '{"type": "stretch"}')),
    'dialog-transphon': script_dialog(
        '{"type": "label", "text": "Choose output file:"}',
        '{"type": "file_selector", "name": "path", "title": "Select text file..."}',
        '{"type": "label", "text": "Select layers separated by a comma, or leave empty to process all layers:"}',
        '{"type": "field", "name": "layers", "default": "1"}',
        '{"type": "label", "text": "Choose annotations:"}',
        '{"type": "check_list", "name": "annotations", "values": ["s03m15m1.TextGrid", "s06f18m1.TextGrid", "s08f16m1.TextGrid", '
        '"s11m25f1.TextGrid"]}',
        '{"type": "label", "text": "Choose event separator:"}',
        '{"type": "radio_buttons", "name": "separator", "values": ["space", "new line", "none"]}', title='"Transphon"'),
}
