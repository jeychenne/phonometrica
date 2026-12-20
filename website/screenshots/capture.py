#!/usr/bin/env python3
"""
Makes the screenshots of the manual and of the website, in the light and the dark theme, from a demo project.

    python3 website/screenshots/capture.py <phonometrica> <Seoul Corpus folder> [scene...]

Use a build with every speech tool (-DWITH_WHISPER=ON -DWITH_ESPEAK=ON): otherwise the dialogs of the Speech menu lack some
of their options. The application runs without a display, with a profile of its own: yours is neither read nor changed. The demo project
is built once, in a temporary folder that --keep reuses. Needs Pillow. The images go to docs/img/ui as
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

from scenes import SCENES

HERE = pathlib.Path(__file__).resolve().parent
IMG = HERE.parent.parent / 'docs' / 'img' / 'ui'
SPEAKERS = ['s06f18m1', 's08f16m1', 's16f22m1', 's19f24f1', 's03m15m1', 's11m25f1', 's13m26m1', 's15m22m1']


def build_project(app, corpus, base):
    (base / 'Corpus').mkdir(parents=True)
    for name in SPEAKERS:
        for extension in ('.TextGrid', '.flac'):
            shutil.copy(corpus / (name + extension), base / 'Corpus')
    for file in (HERE / 'files').iterdir():
        shutil.copy(file, base)
    script = (HERE / 'demo_project.phon').read_text(encoding='utf-8')
    script = script.replace('__BASE__', str(base)).replace('__FILES__', '[' + ', '.join(f'"{s}"' for s in SPEAKERS) + ']')
    path = base / 'build.phon'
    path.write_text(script, encoding='utf-8')
    print('Building the demo project (a minute or two)...')
    subprocess.run([app, '-r', path], env=environment(base / 'home-build'), check=True, stdout=subprocess.DEVNULL)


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
    IMG.mkdir(parents=True, exist_ok=True)
    themes = [args.theme] if args.theme else ['light', 'dark']
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        # A figure does not depend on the theme.
        jobs = [(s, t) for s in args.scenes or SCENES for t in (['light'] if 'figure' in SCENES[s] else themes)]
        for line in pool.map(lambda job: capture(app, base, *job), jobs):
            print(line, flush=True)
    if not args.keep:
        shutil.rmtree(base.parent)


if __name__ == '__main__':
    main()
