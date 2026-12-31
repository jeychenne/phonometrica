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

import pathlib

# The website shows its images in one frame: they all have this size.
WEBSITE = '1562x982'

WORD = dict(open='Corpus/s11m25f1.TextGrid', select='1,73.07,73.9')
# A vowel of this word: unlike those of the word, its mean measurements make sense.
VOWEL = dict(open='Corpus/s11m25f1.TextGrid', select='0,73.53,73.59')
CLOSE_PANELS = ['click Show or hide the project panel', 'action Utilities', 'action Inspector']
SEARCH = ['type Query name=Long vowels', 'type Layer=phoneme', 'choose Search operator=matches', 'type Search text or pattern...=^(aa|ee|ii)$']


def view(file, name, *steps, **options):
    """A view alone, without the panels of the window."""
    return dict(open=file, steps=CLOSE_PANELS + ['wait 800', *steps], shot=name, **options)


DURATIONS = 'Seoul durations.phon-project'
RATE = 'Seoul speech rate.phon-project'     # built by demo_rate.phon: 40 speakers
HEIGHT = dict(open='Vowel height and speech rate.phon-analysis', project=RATE)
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


# The plots of the manual, and one of the datasets that demo_gallery.phon adds for them
GALLERY = (pathlib.Path(__file__).resolve().parents[2] / 'docs' / 'plots' / 'gallery.phon').read_text(encoding='utf-8')
GALLERY_DATA = 'Diphthongs.phon-conc'

# One word, with its phonemes in IPA. The annotation is only changed in memory.
FIGURE_EXAMPLE = """
phon.project.add_file("{base}/Corpus/s11m25f1.flac")
phon.project.add_file("{base}/Corpus/s11m25f1.TextGrid")
var a = get_annotations()[1]
var ipa = {"s0": "s", "vv": "ʌ", "uu": "u", "ll": "l", "ee": "e"}
var word = get_event_index(a, 5, 78.9)
var t1 = get_event_start(a, 5, word)
var t2 = get_event_end(a, 5, word)
for i = get_event_index(a, 1, t1 + 0.01) to get_event_index(a, 1, t2 - 0.01) do
	set_event_text(a, 1, i, ipa[get_event_text(a, 1, i)])
end
set_layer_label(a, 5, "word")
phon.settings["pitch_tracking"]["minimum_pitch"] = 70
phon.settings["pitch_tracking"]["maximum_pitch"] = 200
export_figure(a, "{base}/figure_example.png", {
	"t1": t1, "t2": t2, "panels": ["waveform", "spectrogram", "pitch", "intensity"], "layers": [1, 5],
	"formants": true, "relative_time": true, "width": 16, "height": 12, "dpi": 200})
"""

# The vowels of one speaker, and their formant chart
ONE_SPEAKER = '''
phon.project.load("{base}/Seoul vowels.phon-project")
var conc = get_concordance("{base}/Vowels.phon-conc")
var long = filter(conc, "Speaker == 's11' and 'Duration (ms)' > 70", label = "Vowels of s11")
'''
VOWEL_CHART = '''
view(plot("F1 ~ F2", long, "formant", group = "Vowel", means = true, ellipses = true, level = 0.68, xlim = [2800, 500], ylim = [1000, 150]))
'''

# The pitch after the stops of Korean, one of the plots of the gallery
PITCH = '''
phon.project.load("{base}/Seoul speech rate.phon-project")
phon.project.add_file("{base}/Pitch after stops.phon-conc")
var pitch = get_concordance("{base}/Pitch after stops.phon-conc")
view(plot("F0_st ~ Time", pitch, "trajectory", group = "Stop", facet = "Gender", pool = "Speaker", tracks = false,
          ylab = "F0 (semitones re speaker median)", order = {"Stop": ["lenis", "fortis", "aspirated"]}))
'''

SCENES = {
    # Website and manual
    'annotation': dict(VOWEL, size=WEBSITE, inspector='288', steps=['action Utilities', 'wait 2500']),
    'concordance': dict(open='Vowels.phon-conc', size=WEBSITE, inspector='230', steps=['action Utilities', 'wait 1500']),
    'analysis': dict(HEIGHT, size=WEBSITE, steps=['action Utilities', 'action Inspector', 'wait 1500']),
    'pitch': dict(size=WEBSITE, steps=CLOSE_PANELS + ['wait 1000', 'size ' + WEBSITE, 'wait 1000'], script=PITCH, gallery_data=True),

    # Home page: the same vowel in each of the linked views. The page circles it in the two plots: if the data or the
    # size change, correct the position of the circles in website/pages/index.html.
    'chain-annotation': dict(open='Corpus/s11m25f1.TextGrid', select='0,300.788,300.896', size=WEBSITE, inspector='288',
                             steps=['action Utilities', 'click Show or hide the project panel', 'wait 2500']),
    'chain-concordance': dict(size=WEBSITE, inspector='288', script=ONE_SPEAKER + 'view(long)',
                              steps=['action Utilities', 'click Show or hide the project panel', 'wait 1200', 'scroll QTableView=10000', 'wait 300',
                                     'select 300.7877', 'wait 800']),
    'chain-plot': dict(size=WEBSITE, steps=CLOSE_PANELS + ['wait 1500'], script=ONE_SPEAKER + VOWEL_CHART),
    'chain-model': dict(HEIGHT, size=WEBSITE, steps=CLOSE_PANELS + ['wait 1000', 'tab Diagnostics', 'wait 1500']),

    # A script adapted from the PFC plugin (https://github.com/jeychenne/PFC, GPL-3), after a run: public and local symbols
    # in the outline, the help of the function at the caret, the variables below.
    'scripting': dict(open='add_metadata.phon', project='PFC.phon-project', size=WEBSITE, inspector='300',
                      steps=['wait 1000', 'click Run', 'wait 1500', 'tab Variables', 'keys ' + r'\d' * 32 + r'\r' * 12, 'wait 1500']),

    # Start here
    'main-window': dict(VOWEL, size=WEBSITE, inspector='288', steps=['wait 2500', 'tab Console', 'wait 500']),
    'start': dict(steps=CLOSE_PANELS + ['tab Start', 'wait 800'], size='1100x620'),
    'missing-files': dialog('Locate missing files...', corpus=False),
    'command-palette': dict(open='Vowels.phon-conc', steps=['action Command palette...', 'wait 600', 'type paletteInput=formant', 'wait 600']),
    'inspector-selection': dict(VOWEL, steps=['wait 1500', 'click Selection', 'wait 500'], shot='InfoDock', size='1180x600'),
    'inspector-file': dict(WORD, steps=['wait 1500', 'click File', 'wait 500'], shot='InfoDock', size='1180x620'),
    'inspector-signal': dict(WORD, steps=['wait 1500', 'click Signal', 'wait 500'], shot='InfoDock'),
    'preferences': dialog('Preferences...', 'size 780x860'),
    'shortcuts': dialog('Preferences...', 'select Shortcuts', 'wait 300', 'select Get formants', 'wait 300'),

    # Sound and annotation
    'sound': dict(steps=CLOSE_PANELS + ['wait 800', 'action Formants', 'wait 2500'], shot='SoundView', size='1180x860', script='''
phon.project.load("{base}/Seoul vowels.phon-project")
view(get_sound("{base}/Corpus/s11m25f1.flac"), t1 = 73.03, t2 = 74.16)
'''),
    'layer-dialog': dict(WORD, steps=['wait 1500', 'action Add new layer...', 'wait 800'], shot='dialog'),
    'figure-dialog': dict(WORD, steps=['wait 1500', 'action Export figure...', 'wait 1500'], shot='dialog'),
    'process-sound': dialog('Resample...', 'type File:=Corpus/s03m15m1_16k.wav', 'size 600x960'),

    # Speech tools
    'find-silences': dialog('Find silences...', 'size 564x500'),
    'transcribe': dialog('Transcribe audio...', 'size 620x700'),
    'phonetize': dialog('Phonetize transcriptions...', 'type Your entries:=~/.config/phonometrica/pronunciations.dict', 'size 560x910'),
    'align': dialog('Align transcriptions...', 'type Your entries:=~/.config/phonometrica/pronunciations.dict', 'size 640x1200'),
    'tag': dialog('Tag transcriptions...', 'size 560x800'),
    'anonymize': dialog('Anonymize...', 'choose match=is', 'wait 300', 'type pattern=<PRIVATE.INFO>', 'wait 1000', 'size 560x895', 'wait 500'),

    # Queries and data
    'query-text': dialog('Find in annotations...', *SEARCH, 'size 1000x640'),
    'query-ipa': dialog('Find in annotations...', 'type Query name=Postalveolar fricatives', 'type Layer=phoneme', 'choose Search operator=matches',
                        'type Search text or pattern...=[', 'click Show or hide the IPA keyboard', 'wait 300', 'click ʃ', 'click ʒ', 'keys ]',
                        'size 1000x850'),
    'query-complex': dialog('Find in annotations...', 'click Add constraint at the end', 'click Add constraint at the end', 'wait 300',
                            'type Query name=서울', 'type #4=5', 'type #5=서울', 'type #6=phoneme', 'type #7=s0', 'type #8=phoneme', 'type #9=vv',
                            'choose Temporal relation between constraint #2 and this one=precedes', 'size 1000x640'),
    'query-formants': dialog('Measure formants...', *SEARCH, 'click Semi-automatic (Fast Track)', 'size 1000x810'),
    'query-pitch': dialog('Measure pitch...', *SEARCH),
    'query-voice': dialog('Measure voice quality...', *SEARCH, 'size 1000x790'),
    'query-shape': dialog('Measure spectral shape...', *SEARCH),
    'query-intensity': dialog('Measure intensity...', *SEARCH),
    'protocol-builder': dialog('Build coding protocol...', 'click Load...', 'wait 500', 'action Schwa coding', 'wait 600', 'select Position',
                               r'type Type or paste sample codings here, one per line.=1412\n0122\n1311\n2112\n0424\n1611', 'size 1100x640'),
    'dataset': view('Long vowels.csv', 'DatasetView'),
    'filter': view('Vowels.phon-conc', 'ConcordanceView', 'click Filter', 'wait 400', 'choose F1', 'wait 300',
                   'choose >', 'type value=600', 'wait 800', size='1180x480'),
    'transform': dict(open='Vowels.phon-conc', steps=['wait 1000', 'action Formula column...', 'wait 800', 'choose F1', 'type e.g. log(x), bark(x), x/1000, st(x, 200)=bark(x)',
                                                         'type New column name:=F1 (Bark)', 'wait 600', 'size 480x460'], shot='dialog'),
    'normalize': dict(open='Vowels.phon-conc', steps=['wait 1000', 'action Normalize vowels...', 'wait 800', 'check F1|F2|F3', 'choose Speaker column:=Speaker'], shot='dialog'),
    'semitones': dict(open='Vowel pitch.phon-conc', steps=['wait 1000', 'action Convert to semitones...', 'wait 800', 'choose One frequency per group (e.g. gender)', 'wait 300',
                                                              'choose Group column:=Gender', 'wait 500'], shot='dialog'),
    'note': view('Corpus notes.md', 'NoteView'),
    'script': dict(open='Vowel lengths.phon', steps=['action Inspector', 'wait 800', 'click Run', 'wait 1500'], size='1180x860'),

    # The figure at the top of the page on figures: not a picture of a window, but the file that the script makes.
    'figure-example': dict(script=FIGURE_EXAMPLE, figure='figure_example.png'),

    # Every plot of the gallery of the manual, from the script that the manual displays
    'gallery': dict(script=GALLERY, gallery=True),

    # Statistics
    'stat-summary': analysis(HEIGHT['open'], project=RATE),
    'stat-comparison': analysis(HEIGHT['open'], 'click Compare…', 'wait 2500', 'tab Comparison', project=RATE),
    'stat-posthoc': analysis(HEIGHT['open'], 'tab Post-hoc', 'choose Compare=Vowel', 'wait 1500', project=RATE),
    'stat-diagnostics': analysis('Vowel duration.phon-analysis', 'tab Diagnostics', 'choose Plot=Scaled Residuals Q-Q', 'wait 4000', project=DURATIONS),
    'stat-residuals': dict(analysis('Vowel duration.phon-analysis', 'tab Diagnostics', *DETACH, project=DURATIONS), shot='PlotWidget'),
    'stat-residual-acf': dict(analysis('Formant tracks.phon-analysis', 'tab Diagnostics', 'choose Plot=Residual ACF', *DETACH), shot='PlotWidget'),
    'stat-effects': analysis(HEIGHT['open'], 'tab Effects', 'choose Effect of=Rate', 'choose by=Vowel', 'wait 1500', project=RATE),
    'stat-explore': analysis(HEIGHT['open'], 'tab Explore', 'choose Plot=Boxplot', 'choose X=Vowel', 'choose Y=F1', 'wait 1500', project=RATE),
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
    'dialog-check-list': script_dialog('{"type": "check_list", "name": "annotations", "values": ["s03m15m1.TextGrid", "s06f18m1.TextGrid"]}'),
    'dialog-radio-buttons': script_dialog('{"type": "radio_buttons", "name": "tough_choice", "values": ["blue pill", "red pill"], '
                                          '"title": "Tough choice", "default": 1}'),
    'dialog-combo-box': script_dialog('{"type": "combo_box", "name": "choice", "values": ["blue pill", "red pill"], "default": 2}'),
    'dialog-container': script_dialog(container(*BUTTONS)),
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
