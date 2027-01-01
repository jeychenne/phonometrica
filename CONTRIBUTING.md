# Contributing to Phonometrica

Contributions are welcome: bug reports, suggestions, corrections to the documentation, plugins and code.

## Bug reports and suggestions

Open an [issue](https://github.com/jeychenne/phonometrica/issues/new/choose) or write to
<julien.eychenne@usherbrooke.ca>. Please search the existing issues first.

A bug report is most useful with:

- the version of Phonometrica (**Help > About Phonometrica**) and your operating system;
- the steps that reproduce the problem, and the exact text of any error message;
- a small file that shows the problem (annotation, sound, data table or script), if you can share one.

Issues are public. Do not attach recordings, transcriptions or data that identify speakers, or that you are not
allowed to distribute.

## Questions about statistical results

For a result that seems wrong, include the formula, the family, the estimation method and, if possible, the data (or
simulated data that show the same problem). The corresponding result in another program, such as R or Stan, with the
code that produced it, helps a great deal.

## Code

Before starting on a new feature or a large change, open an issue to discuss it. Small fixes can be sent directly as a
pull request against `main`.

- [BUILD.md](BUILD.md) explains how to build the application, run the tests and read the results of continuous
  integration.
- Follow the style of the surrounding code, and keep a pull request to a single subject.
- Start each C++ file with this header, followed by more details if necessary. The license is not repeated:

  ```cpp
  // Phonometrica — subject of the file, in one sentence.
  // Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
  ```

- Add a test for a bug fix or a new behaviour (see [test/README.md](test/README.md)).
- Update the manual (`docs/`) when a change is visible to users, including changes to the scripting API.
- A new third-party library or borrowed code must have a license compatible with the GNU GPL, version 3, and be listed
  in `docs/about/acknowledgements.rst`.

## Documentation

The manual is in `docs/`, in reStructuredText, and `docs/mkdoc.sh` builds it on its own. The script editor takes part
of its help from the API pages: after changing a page of `docs/scripting/api`, run `tools/generate_api_manual.py` and
commit the updated `phon/include/api_manual.hpp`.

## Plugins

Many additions do not require any change to the application: they can be written as plugins in Phonometrica's
scripting language. See the Scripting section of the [manual](https://www.phonometrica-ling.org).

## License

Phonometrica is distributed under the [GNU General Public License](LICENSE), version 3 or later. By submitting a
contribution, you agree that it is distributed under the same terms.
