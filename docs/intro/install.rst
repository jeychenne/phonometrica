Installation
============

Phonometrica is available for Windows, macOS and Linux. The installers can be found on the `download page
<https://www.phonometrica-ling.org/download.html>`_.

Windows
-------

Double-click ``setup_phonometrica.exe`` and follow the instructions. Phonometrica is then available in the Start menu.

Since the installer is not signed, Windows may display a message saying that it protected your PC. In this case, click **More info**,
then **Run anyway**.

macOS
-----

There are two versions, one for Macs with an Apple processor (M1 or later), which requires macOS 13.3 (Ventura) or later, and one for
Macs with an Intel processor, which requires macOS 11 (Big Sur) or later. Open the disk image and drag **Phonometrica** to the **Applications** folder.

Since the application is not signed, macOS may refuse to open it the first time. In this case, open **System Settings**, choose
**Privacy & Security** and click **Open Anyway**.

Linux
-----

The package is intended for Ubuntu 26.04 and Linux Mint 27, on computers with a 64-bit Intel or AMD processor. Open a terminal in the
folder that contains the file and type the following command, replacing the version number if necessary:

.. code:: bash

    sudo apt install ./phonometrica_1.0.0_amd64.deb

On other distributions, Phonometrica must be built from source.

Optional components
-------------------

- **Praat.** If Praat is installed, sounds and annotations can be opened in it directly from Phonometrica (see
  :ref:`praat-integration`).
- **Speech models.** The models used for transcription, alignment and other speech tools are not included in the installer. They are
  downloaded the first time that you need them (see :doc:`../speech/index`). On a computer with an Intel or AMD processor, they
  require a processor that supports AVX2 (most processors since 2013; see :ref:`speech-requirements`).

Building from source
--------------------

The source code is available on `GitHub <https://github.com/jeychenne/phonometrica>`_. The following components are required:

- a compiler that supports C++20 (GCC 11, Clang 14, Visual Studio 2022, or later) and CMake 3.20 or later;
- Qt 6.5 or later (6.11 on macOS), with the modules Widgets, Svg, PrintSupport and Network;
- QScintilla, built with the same version of Qt;
- the headers of Boost.Math, and libsndfile.

The other dependencies are included in the source code. The file ``BUILD.md`` contains detailed instructions for each system.
