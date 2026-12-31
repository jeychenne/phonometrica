#!/usr/bin/env python3
"""
Makes the screenshots of the manual and of the website, in the light and the dark theme, from a demo project.

    python3 website/screenshots/capture.py <phonometrica> <Seoul Corpus folder> [scene...]

Use a build with every speech tool (-DWITH_WHISPER=ON -DWITH_ESPEAK=ON): otherwise the dialogs of the Speech menu lack some
of their options. The application runs without a display, with a profile of its own: yours is neither read nor changed. The demo project
is built once, in a temporary folder that --keep reuses. The pictures of the mixed model need a second project, with 40
speakers, which takes much longer to build. The scene "gallery" draws all the plots of docs/plots/gallery.phon, in docs/img/plots.
Needs Pillow. The images go to docs/img/ui as
<scene>-light.webp and <scene>-dark.webp; website/build.py copies those that the website shows.

Each scene says what to open and the steps that lead to the picture (see phon/gui/ui_steps.hpp).
"""

import argparse
import concurrent.futures
import os
import pathlib
import shutil
import subprocess
import tempfile

from PIL import Image

from scenes import GALLERY_DATA, RATE, SCENES

HERE = pathlib.Path(__file__).resolve().parent
IMG = HERE.parent.parent / 'docs' / 'img' / 'ui'
PLOTS = IMG.parent / 'plots'
SPEAKERS = ['s06f18m1', 's08f16m1', 's16f22m1', 's19f24f1', 's03m15m1', 's11m25f1', 's13m26m1', 's15m22m1']
# One recording from each speaker of the corpus, for the second project
ALL_SPEAKERS = sorted(SPEAKERS + ['s01m16f1', 's02m16f1', 's04m15m1', 's05m16f1', 's07f16m1', 's09f17f1', 's10f17f1', 's12m23f1',
                                  's14m23m1', 's17f24f1', 's18f27m1', 's20f24f1', 's21m31m1', 's22m37m1', 's23m36f1', 's24m36f1',
                                  's25m32f1', 's26f32f1', 's27f32f1', 's28f34m1', 's29f37m1', 's30f38m1', 's31m43m1', 's32m43m1',
                                  's33m44m1', 's34m47f1', 's35m43f1', 's36f43m1', 's37f46m1', 's38f46f1', 's39f43f1', 's40f43f1'])


def copy_recordings(corpus, base, names):
    (base / 'Corpus').mkdir(parents=True, exist_ok=True)
    for name in names:
        for extension in ('.TextGrid', '.flac'):
            if not (base / 'Corpus' / (name + extension)).exists():
                shutil.copy(corpus / (name + extension), base / 'Corpus')


def run_builder(app, base, builder, names):
    script = (HERE / builder).read_text(encoding='utf-8')
    names_list = lambda items: '[' + ', '.join(f'"{s}"' for s in items) + ']'
    script = script.replace('__BASE__', str(base)).replace('__FILES__', names_list(names))
    script = script.replace('__SORTED_FILES__', names_list(sorted(names)))
    path = base / ('build_' + builder)
    path.write_text(script, encoding='utf-8')
    subprocess.run([app, '-r', path], env=environment(base / 'home-build'), check=True, stdout=subprocess.DEVNULL)


def build_project(app, corpus, base):
    copy_recordings(corpus, base, SPEAKERS)
    for file in (HERE / 'files').iterdir():
        shutil.copy(file, base)
    print('Building the demo project (a minute or two)...', flush=True)
    run_builder(app, base, 'demo_project.phon', SPEAKERS)


def build_rate_project(app, corpus, base):
    copy_recordings(corpus, base, ALL_SPEAKERS)
    shutil.copy(HERE / 'files' / 'Speech rate.phon', base)
    print('Building the project with 40 speakers (about ten minutes)...', flush=True)
    run_builder(app, base, 'demo_rate.phon', ALL_SPEAKERS)


def build_gallery_data(app, base):
    print('Measuring the data of the gallery (about three minutes)...', flush=True)
    run_builder(app, base, 'demo_gallery.phon', [])


def environment(home, **variables):
    (home / '.config').mkdir(parents=True, exist_ok=True)
    data = home / '.local' / 'share'
    # The dialogs of the Speech menu say which models are installed.
    models = pathlib.Path.home() / '.local' / 'share' / 'phonometrica' / 'Models'
    if models.is_dir() and not (data / 'phonometrica').exists():
        (data / 'phonometrica').mkdir(parents=True)
        (data / 'phonometrica' / 'Models').symlink_to(models)
    return {**os.environ, 'HOME': str(home), 'XDG_CONFIG_HOME': str(home / '.config'), 'XDG_DATA_HOME': str(data),
            'QT_QPA_PLATFORM': 'offscreen', **variables}


def capture(app, base, name, theme):
    scene = SCENES[name]
    home = pathlib.Path(tempfile.mkdtemp(dir=base.parent, prefix='shot-'))
    # A copy of the project's small files, so that scenes do not change them for one another.
    work = home / 'Seoul'
    work.mkdir()
    if scene.get('corpus', True):
        (work / 'Corpus').symlink_to(base / 'Corpus')
    for file in base.iterdir():
        if file.is_file() and file.suffix != '.csv' or file.name == 'Long vowels.csv':
            text = file.read_text(encoding='utf-8')
            (work / file.name).write_text(text.replace(str(base), str(work)), encoding='utf-8')
    png = home / 'shot.png'
    fill = lambda text: text.replace('{base}', str(work))
    steps = [fill(s) for s in scene.get('steps', [])]
    steps += ['wait 700', f'shot {scene.get("shot", "window")}={png}', 'exit']
    (home / 'steps.txt').write_text('\n'.join(steps), encoding='utf-8')
    env = environment(home, QT_SCALE_FACTOR='2', PHON_THEME=theme, PHON_GUI_SMOKE='60',
                      PHON_GUI_SIZE=scene.get('size', '1180x780'),
                      PHON_GUI_INSPECTOR_WIDTH=scene.get('inspector', '300'), PHON_GUI_STEPS=str(home / 'steps.txt'))
    command = [app]
    if 'script' in scene:
        scripts = home / '.config' / 'phonometrica' / 'Scripts'
        scripts.mkdir(parents=True)
        (scripts / 'scene.phon').write_text(fill(scene['script']), encoding='utf-8')
    else:
        command.append(str(work / scene.get('project', 'Seoul vowels.phon-project')))
        if 'run' in scene:
            (work / 'Scene.phon').write_text(fill(scene['run']), encoding='utf-8')
            env['PHON_GUI_OPEN'] = str(work / 'Scene.phon')
        if 'open' in scene:
            env['PHON_GUI_OPEN'] = fill('{base}/' + scene['open'])
        if 'select' in scene:
            env['PHON_GUI_SELECT'] = scene['select']
    run = subprocess.run(command, env=env, timeout=90, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    notes = [line for line in run.stderr.split('\n') if line.startswith('[steps]')]
    if not png.exists():
        return f'{name}-{theme}: NO PICTURE (exit code {run.returncode}) {" ".join(notes)} {run.stderr[-300:]}'
    if 'gallery' in scene:
        PLOTS.mkdir(exist_ok=True)
        pictures = sorted(work.glob('*.png'))
        for path in pictures:
            Image.open(path).convert('RGB').save(PLOTS / f'{path.stem}.webp', quality=82, method=6)
        # The script prints an error in the console of the application only.
        expected = scene['script'].count('\n# === ')
        shutil.rmtree(home)
        return f'gallery: {len(pictures)} plots' + ('' if len(pictures) == expected else f' instead of {expected}: ERROR in gallery.phon')
    if 'figure' in scene:
        target = IMG.parent / scene['figure']
        shutil.copy(work / scene['figure'], target)
        shutil.rmtree(home)
        return f'{target.name}: {target.stat().st_size // 1024} KB'
    target = IMG / f'{name}-{theme}.webp'
    picture = Image.open(png).convert('RGB')
    picture.save(target, quality=72, method=6)
    shutil.rmtree(home)
    return f'{target.name}: {picture.width}x{picture.height}, {target.stat().st_size // 1024} KB {" ".join(notes)}'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('app', type=pathlib.Path)
    parser.add_argument('corpus', type=pathlib.Path)
    parser.add_argument('scenes', nargs='*')
    parser.add_argument('--keep', type=pathlib.Path, help='folder of the demo project, built if it does not exist')
    parser.add_argument('--theme', choices=('light', 'dark'), help='one theme only')
    parser.add_argument('--jobs', type=int, default=4, help='pictures taken at the same time')
    args = parser.parse_args()
    app = args.app.resolve()
    base = args.keep.resolve() if args.keep else pathlib.Path(tempfile.mkdtemp()) / 'demo'
    if not base.exists():
        build_project(app, args.corpus, base)
    scenes = [SCENES[s] for s in args.scenes or SCENES]
    gallery = any('gallery' in s or 'gallery_data' in s for s in scenes)
    if not (base / RATE).exists() and (gallery or any(s.get('project') == RATE for s in scenes)):
        build_rate_project(app, args.corpus, base)
    if gallery and not (base / GALLERY_DATA).exists():
        build_gallery_data(app, base)
    IMG.mkdir(parents=True, exist_ok=True)
    themes = [args.theme] if args.theme else ['light', 'dark']
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        # Figures do not depend on the theme.
        fixed = lambda s: 'figure' in SCENES[s] or 'gallery' in SCENES[s]
        jobs = [(s, t) for s in args.scenes or SCENES for t in (['light'] if fixed(s) else themes)]
        for line in pool.map(lambda job: capture(app, base, *job), jobs):
            print(line, flush=True)
    if not args.keep:
        shutil.rmtree(base.parent)


if __name__ == '__main__':
    main()
