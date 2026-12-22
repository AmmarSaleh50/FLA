# FLACI in C++

A native C++23/Qt 6 port of [FLACI](https://github.com/gitmh/FLACI) (**F**ormal **L**anguages, **A**utomata,
**C**ompilers and **I**nterpreters), the learning environment by Michael Hielscher. Ported from commit `dd4a8ce`.

| Module | What it does |
|---|---|
| Formal languages | Alphabets, words, sets of words and languages, with examples to click |
| Regular expressions | Explanations and tasks, syntax diagrams, comparison, random words, conversion to automata and grammars |
| Context-free grammars | Text and syntax diagram editor, parse trees, derivations, LL(1) check, normal forms, conversions |
| Abstract automata | DFA, NFA, Mealy, Moore, pushdown automata and Turing machines: editing, simulation, transformations, export |
| Compilers and interpreters | T-diagrams with a generator for LALR(1) and LL(1) compilers |

The user interface is available in English and German.

## Compared with the Electron version

| Measured on one Windows 11 notebook | C++ | Electron |
|---|---|---|
| Start until the first page is visible | 612 ms | 892 ms |
| Open a module for the first time | 11–35 ms | 37–89 ms |
| Memory on the first page (private working set) | 39 MB | 101 MB |
| Size on disk | 57 MB | 286 MB |

Running generated compilers is still faster in Electron (5000 terms: 9 ms, C++ 19 ms). [All results](benchmark/README.md) and
[how the slowest parts became 10 times faster](benchmark/SPEED.md).

## Build

Needs CMake 3.21, a compiler and standard library with C++23 (tried: GCC 13), and Qt 6.5 or later with the modules Core, Gui,
Widgets, Svg, Qml, Network and Test.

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
flaci [--module languages|regexp|grammars|automata|compilers] [--lang en|de]
      [--storage file.json] [--server address] [--screenshot picture.png] [file.json | web link | password reset link]
```

`file.json` is an exported item that is opened in the module given with `--module`. A web link such as
`https://flaci.com/Gxxxxxxxx` opens the published item. `--server ""` switches all network functions off.

## Account and published items

The program uses the server of flaci.com like the original: login and registration, items stored in the account,
the collection of published items, publishing, and web links. Nothing is sent before one of these functions is used.
Changes made without a connection are kept and sent later. As in the original, the token of the login is stored in the
storage file. The server itself is not part of the published source code of FLACI and therefore not of this port.

## Source code

| Directory | Content |
|---|---|
| `src/core` | Algorithms without user interface: automata, grammars, LR tables, regular expressions, storage, translations |
| `src/generator` | Compiler generator (port of the Jison based one) and execution of JavaScript |
| `src/gui` | Theme, dialogs, document lists and syntax diagrams shared by the modules |
| `src/modules/*` | One directory per module; `vcc` is the compiler editor used by `compilers` |
| `src/app` | Main window |
| `tests` | See below |
| `benchmark` | Comparison of speed and memory with the Electron version, and [report about the optimisations](benchmark/SPEED.md) |

## Tests

`tests/app/test_online.cpp` tests accounts, synchronisation and publishing against a stand-in for the server
(`fakeserver.h`). These functions have not been tested with a real account.

The algorithms are compared with the original: `generate_fixtures.js` in the test directories runs the original
JavaScript under Node.js and records the results, which the C++ tests have to reproduce. The recorded results are part of the
source code, so Node.js is only needed to record them again. The user interface has Qt tests, and `tests/app` runs
the whole program. With `FLACI_SCREENSHOTS=<directory>` most of them save pictures of the user interface.

## Pages whose templates are missing in the original repository

- **Password reset:** offered after requesting the email. The link from the email is pasted there or passed as command line
  argument.
- **Translation:** in the language menu. The original saves the texts on the web server for everyone. Here they are stored on
  this computer, used by the program and can be saved as a file, because the texts of this port differ from those of the
  website.
- **Book:** the website has no such page either and shows the start page. The description that exists in the texts is shown.

## Differences from the original

Semantic actions and generated compilers are still JavaScript, because they are written by the user. They run in Qt's
JavaScript engine, which supports roughly ES2016, and are stopped after 10 seconds. HTML output is shown without
running scripts in it.

They have no web page around them. Instead there is a small document (`resources/js/dom.js`) without layout, the canvas,
the usual functions of jQuery, and d3, jsPDF, musical.js, audiosynth, Pablo and Moment.js. `saveAs`,
download links, `Clipboard` and `html2canvas` work; the latter uses the layout of Qt. Widgets of jQuery UI keep their
options and values, but are not displayed. `$.ajax`, `XMLHttpRequest` and `fetch` can read
answers of servers which permit it (CORS), as on the website, with GET, HEAD and POST. Timers run in virtual time, and sound is played when the script has finished.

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
- **Compilers:** the predefined TDL compiler produces working compilers instead of ones that always return `true`. LL(1)
  parsers escape special characters and do not hang on expressions matching the empty word.
- **T-diagrams:** elements without content are skipped instead of stopping the run silently. Exports contain no
  duplicate compilers. The generator chosen in the compiler editor is kept.

### Operation

- Panels can be resized. Undo, redo and delete have keyboard shortcuts.
- Text is shown in the system font, because Qt cannot load the web version of Roboto.
- Documents are stored in one JSON file in the user's application data directory. A damaged file is kept as a copy.

## Licence

MIT like the original, see `LICENSE`. Other components are listed in `THIRD_PARTY.md`.
