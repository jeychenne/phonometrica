# Building a .deb package for Phonometrica

## File placement

Copy the provided files into your source tree:

```
phonometrica/
├── debian/
│   ├── changelog
│   ├── control
│   ├── copyright
│   ├── rules
│   └── source/
│       └── format
├── packaging/
│   └── linux/
│       ├── phonometrica.desktop
│       └── org.phonometrica.Phonometrica.metainfo.xml
```


## Install build dependencies (on Ubuntu 26.04 / Linux Mint 27)

```bash
sudo apt install \
  build-essential debhelper cmake \
  qt6-base-dev qt6-svg-dev libqt6printsupport6 \
  libqscintilla2-qt6-dev libsndfile1-dev libasound2-dev libboost-dev \
  python3-sphinx devscripts fakeroot lintian
```

On Ubuntu, `qt6-base-dev`, `libqscintilla2-qt6-dev` and other packages are
in the `universe` component, which is enabled by default.


## Build the .deb

From the root of your source tree:

```bash
# Option A: Full source+binary build (recommended for redistribution)
dpkg-buildpackage -us -uc -b

# Option B: Quick unsigned binary-only build
dpkg-buildpackage -us -uc -b --no-sign
```

`packaging/linux/build_deb.sh` runs option A, from any folder. The workflow
`.github/workflows/linux.yml` uses it on GitHub, where each run keeps its
package (see "Continuous integration" in `BUILD.md`).

These commands produce a `.deb` file one directory up:

```
../phonometrica_1.0.0_amd64.deb
```

## Verify the package

```bash
# Lint for policy violations
lintian ../phonometrica_1.0.0_amd64.deb

# Inspect contents
dpkg-deb -c ../phonometrica_1.0.0_amd64.deb

# Test install
sudo dpkg -i ../phonometrica_1.0.0_amd64.deb
# If dependencies are missing:
sudo apt -f install

# Check the installed application: files, script, main window
for check in files script window; do packaging/linux/check_installed.sh $check; done
```

## What gets installed

- `/usr/bin/phonometrica` — the binary
- `/usr/share/applications/phonometrica.desktop` — desktop integration
- `/usr/share/metainfo/org.phonometrica.Phonometrica.metainfo.xml` — AppStream metadata
- `/usr/share/icons/hicolor/scalable/apps/org.phonometrica.Phonometrica.svg` — app icon
- `/usr/share/phonometrica/` — the manual (`docs`), the pause detection model (`models`) and the espeak-ng data

The package installs to `/usr` rather than `/usr/local`: the system refreshes
the menu and the icon cache after an install only for `/usr/share`, and a
running session does not notice a new `/usr/local/share/applications` folder,
so the application would not show up in the menu before the next login.


## Cross-distro notes

The .deb requires at least the library versions of the system it was built
on (glibc, Qt 6, libsndfile, ALSA, QScintilla). In practice, for a package
built on Ubuntu 26.04 or Linux Mint 27 (glibc 2.43, Qt 6.10):

- **Ubuntu 26.04 (resolute)** and **Linux Mint 27** — native targets. Mint 27
  is based on Ubuntu 26.04, so one package serves both
- **Ubuntu 24.04, Linux Mint 22, Debian 13 (trixie)** — will not install:
  their glibc and Qt 6 are too old. Build from source there, or build a
  separate package in a container or chroot (pbuilder/sbuild) of that system

## Window frames

`qt6-wayland` and `qt6-gtk-platformtheme` are only recommended, but `apt`
installs them by default. They matter for the look of the application:

- **Ubuntu (GNOME, Wayland)** — GNOME does not draw the title bars of Wayland
  windows. Qt draws them, with the Adwaita frame of `qt6-wayland`
- **Linux Mint (Cinnamon)** — in the Wayland session, Phonometrica runs through
  XWayland so that Cinnamon draws the frames (see `prefers_xwayland()` in
  `phon/phonometrica.cpp`)

`QT_QPA_PLATFORM=wayland` or `QT_QPA_PLATFORM=xcb` overrides this choice.


## Version bumps

When you release a new version, update:

1. `CMakeLists.txt` — `PHON_VERSION_*` variables
2. `debian/changelog` — add a new entry at the top:

```bash
dch -v 1.0.0-1 "Release 1.0.0"
```

3. `packaging/linux/org.phonometrica.Phonometrica.metainfo.xml` — add a
   new `<release>` element

