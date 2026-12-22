# FLA in C++

**F**ormal **L**anguages and **A**utomata: a native C++23/Qt 6 port of the theory part of
[FLACI](https://github.com/gitmh/FLACI), the learning environment by Michael Hielscher. Ported from commit `dd4a8ce`.

The C and I of FLACI, compilers and interpreters, are not part of this program. Their tile on the home page opens
[Crafting Interpreters](https://craftinginterpreters.com/) by Robert Nystrom in the browser.

| Branch | Content |
|---|---|
| `fla` (default) | This program: only the theory, only C++ |
| [`cpp`](https://github.com/AmmarSaleh50/FLACI/tree/cpp) | The complete port of FLACI with the compiler module, which runs JavaScript |
| [`main`](https://github.com/AmmarSaleh50/FLACI/tree/main) | The original web application, unchanged |

| Module | What it does |
|---|---|
| Formal languages | Alphabets, words, sets of words and languages, with examples to click |
| Regular expressions | Explanations and tasks, syntax diagrams, comparison, random words, conversion to automata and grammars |
| Context-free grammars | Text and syntax diagram editor, parse trees, derivations, LL(1) check, normal forms, conversions |
| Abstract automata | DFA, NFA, Mealy, Moore, pushdown automata and Turing machines: editing, simulation, transformations, export |

The user interface is available in English and German, and in a light and a dark theme.

The [comparison with the Electron version](https://github.com/AmmarSaleh50/FLACI/blob/cpp/benchmark/README.md) was
measured with the complete port. FLA takes 40 MB on disk, the complete port 57 MB and the Electron version 286 MB.

## Build

Needs CMake 3.21, a compiler and standard library with C++23 (tried: GCC 13), and Qt 6.5 or later with the modules Core, Gui,
Widgets, Svg, Network and Test. There is no JavaScript in this branch and no JavaScript engine in the program.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<path to Qt>
cmake --build build
ctest --test-dir build
cmake --install build --prefix dist    # program with the Qt libraries it needs
```

On Windows the compiler and Qt must be in the `PATH`, e.g. with Qt 6.8.3 and MinGW 13.1 in Git Bash:

```sh
export PATH="<Qt>/Tools/mingw1310_64/bin:<Qt>/6.8.3/mingw_64/bin:$PATH"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="<Qt>/6.8.3/mingw_64" -DCMAKE_CXX_COMPILER=g++
```

It has been built and all tests pass on Windows 11 (MinGW 13.1) and Ubuntu 24.04 (GCC 13.3). macOS has not been tried.
On Linux the installed program needs the usual packages for Qt programs, e.g. `libopengl0`, `libxcb-cursor0`,
`libxcb-icccm4`, `libxcb-keysyms1`, `libxcb-xkb1` and `libxkbcommon-x11-0`.

## Command line

```
fla [--module languages|regexp|grammars|automata] [--lang en|de]
    [--storage file.json] [--server address] [--screenshot picture.png] [file.json | web link | password reset link]
```

`file.json` is an exported item that is opened in the module given with `--module`. A web link such as
`https://flaci.com/Gxxxxxxxx` opens the published item. `--server ""` switches all network functions off.

## Dark mode

The program follows the light or dark setting of the system until the moon or sun button in the header is clicked. That
choice is kept in the storage file under the key `theme` (`light` or `dark`; without it the system decides). Open editors
change at once. Exported pictures (PNG and SVG) are always light, because they are meant for documents.

For changes to the source code:

- All colours that differ between the themes are pairs of a light and a dark one. The shared ones are in `namespace color`
  in `src/gui/theme.h`, special ones next to the code that draws with them. `color::Text()` returns the current one.
- Style sheets name them, e.g. `setThemedStyle(widget, "color: @Text;")`, and are updated when the theme changes. A name
  used for the first time has to be added to the list in `themed()` in `theme.cpp`.
- Widgets that keep coloured content, such as HTML or pixmaps, create it again on `ThemeNotifier::changed`. The main
  window calls `retranslate()` of every module for this.
- Code that draws pictures for export creates a `LightColors` object first.

## Account and published items

The program uses the server of flaci.com like the original: login and registration, items stored in the account,
the collection of published items, publishing, and web links. Nothing is sent before one of these functions is used.
Changes made without a connection are kept and sent later. As in the original, the token of the login is stored in the
storage file. The server itself is not part of the published source code of FLACI and therefore not of this port.

## Source code

| Directory | Content |
|---|---|
| `src/core` | Algorithms without user interface: automata, grammars, LR tables, regular expressions, storage, translations |
| `src/gui` | Theme, dialogs, document lists and syntax diagrams shared by the modules |
| `src/modules/*` | One directory per module |
| `src/app` | Main window |
| `tests` | See below |

## Tests

`tests/app/test_online.cpp` tests accounts, synchronisation and publishing against a stand-in for the server
(`fakeserver.h`). These functions have not been tested with a real account.

The algorithms are compared with the original: the `.json` files in the test directories contain results of the original
JavaScript, which the C++ tests have to reproduce. The scripts that recorded them are on the branch `cpp`. The user
interface has Qt tests, and `tests/app` runs the whole program. With `FLACI_SCREENSHOTS=<directory>` most of them save
pictures of the user interface.

## Pages whose templates are missing in the original repository

- **Password reset:** offered after requesting the email. The link from the email is pasted there or passed as command line
  argument.
- **Translation:** in the language menu. The original saves the texts on the web server for everyone. Here they are stored on
  this computer, used by the program and can be saved as a file, because the texts of this port differ from those of the
  website.
- **Book:** the website has no such page either and shows the start page. The description that exists in the texts is shown.

## Differences from the original

Words with too many parse trees get a single one from an LALR(1) parser, as in the original. The original generates JavaScript
for it, here the table is used directly. This also works for terminals containing `\`.

The program uses the same storage file as the complete port. T-diagrams and compilers in it are kept, but not shown and
not synchronised.

### Texts

About 150 English texts were missing and appeared in German. They are translated now, as is the English reference in the
German version. The help texts of the automaton transformations were placeholders in both languages and have been written.
The "About" page has been restored from its texts.

### Corrected errors

- **Automaton to regular expression:** results are correct for all tested automata; the original fails for some of them.
  Ranges such as `[a-c]` are only used for consecutive characters. The empty language is reported.
- **Minimal DFA:** merged loops keep their source state (it was -1).
- **Regular expressions:** back references match the group they name.
- **Languages:** no duplicate empty word, words are inserted in the correct order, and "more" no longer hangs. Long
  subwords over large alphabets are found quickly.
- **Endless loops:** calculations on FIRST/FOLLOW sets, random words and derivations are limited.
- **Grammars:** opening the diagram of a faulty grammar no longer erases its text. Terminals containing `'` work.

### Operation

- There is a dark theme, see above.
- Panels can be resized. Undo, redo and delete have keyboard shortcuts.
- Text is shown in the system font, because Qt cannot load the web version of Roboto.
- Documents are stored in one JSON file in the user's application data directory. A damaged file is kept as a copy.

## Licence

MIT like the original, see `LICENSE`. Other components are listed in `THIRD_PARTY.md`.
