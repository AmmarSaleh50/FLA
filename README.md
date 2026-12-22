# FLA in C++

**F**ormal **L**anguages and **A**utomata: a native C++23/Qt 6 port of the theory part of
[FLACI](https://github.com/gitmh/FLACI), the learning environment by Michael Hielscher. Ported from commit `dd4a8ce`.

The C and I of FLACI, compilers and interpreters, are not part of this program. Their state on the start page
opens [Crafting Interpreters](https://craftinginterpreters.com/) by Robert Nystrom in the browser. The program
asks before, until "Don't ask again" is checked (key `openWebsite` in the storage file).

## Themes

The brush in the header opens the choice of the theme. Each one has a dark and a light variant.

<table>
  <tr>
    <th width="50%">Classic</th>
    <th width="50%">Chalkboard</th>
  </tr>
  <tr>
    <td><img src="docs/themes/classic.png" alt="Start page in the theme Classic, dark and light"></td>
    <td><img src="docs/themes/chalkboard.png" alt="Start page in the theme Chalkboard, dark and light"></td>
  </tr>
  <tr>
    <th width="50%">Blueprint</th>
    <th width="50%">Arcade</th>
  </tr>
  <tr>
    <td><img src="docs/themes/blueprint.png" alt="Start page in the theme Blueprint, dark and light"></td>
    <td><img src="docs/themes/arcade.png" alt="Start page in the theme Arcade, dark and light"></td>
  </tr>
</table>

- **Classic** (default, in its light variant): the blue and grey of the original FLACI.
- **Chalkboard**: drawn by hand with chalk or markers, dots behind diagrams.
- **Blueprint**: a technical drawing with straight lines on ruled paper.
- **Arcade**: violet with bright pink and cyan.

More about them: [Changing themes](#changing-themes).

The same menu offers twelve icons for the program (the third one is the default):

<p>
  <img src="resources/icons/delta.svg" alt="Icon delta" width="72">
  <img src="resources/icons/letters.svg" alt="Icon letters" width="72">
  <img src="resources/icons/tape.svg" alt="Icon tape" width="72">
  <img src="resources/icons/words.svg" alt="Icon words" width="72">
  <img src="resources/icons/graph.svg" alt="Icon graph" width="72">
  <img src="resources/icons/transition.svg" alt="Icon transition" width="72">
  <img src="resources/icons/hierarchy.svg" alt="Icon hierarchy" width="72">
  <img src="resources/icons/tree.svg" alt="Icon tree" width="72">
  <img src="resources/icons/start.svg" alt="Icon start" width="72">
  <img src="resources/icons/key.svg" alt="Icon key" width="72">
  <img src="resources/icons/arrival.svg" alt="Icon arrival" width="72">
  <img src="resources/icons/robot.svg" alt="Icon robot" width="72">
</p>

The window and the taskbar change at once, and the choice is kept under the key `appIcon`. The exe file and shortcuts to it
keep the default icon.

## Modules and branches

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

The user interface is available in English and German.

The [comparison with the Electron version](https://github.com/AmmarSaleh50/FLACI/blob/cpp/benchmark/README.md) was
measured with the complete port. FLA takes 42 MB on disk, the complete port 57 MB and the Electron version 286 MB.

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

## User interface

The design comes from the subject:

- **The start page is an automaton.** Its states are the modules. Click a state or press the letter on its transition.
  The compilers have a dashed circle instead of an accepting state, because they are outside of the program.
- **The navigation is the tape of a Turing machine.** Every module is a cell with a symbol of its notation, and the head
  stands at the open one. In a narrow window only the open module shows its name.
- **There are four [themes](#themes).** Every module has its own colour in each of them.
- The first card of the lists of grammars and automata creates a new item.

Animations are left out if they are switched off in the settings of Windows.

The icons are `resources/icons/*.svg`; `<name>-small.svg` is used up to 24 pixels if it exists. A new one has to be added to
`AppIcons` in `src/app/appicon.h`, `flaci.qrc` and the texts. The exe file has `resources/images/flaLogo.ico`, a copy of the
default icon.

For changes to the source code:

| File | Content |
|---|---|
| `src/app/homepage.cpp` | The automaton; places and transitions are in the table `Places` |
| `src/app/tape.cpp` | The navigation |
| `src/app/moduleicons.cpp` | Name, symbol and colour of every module |
| `src/app/themepicker.cpp` | The choice of the theme |
| `src/gui/chalk.cpp` | Lines and backgrounds of diagrams in the style of the theme, check whether animations are wanted |
| `src/gui/colors.h` | The colours of all themes |
| `src/gui/theme.cpp` | Fonts, style sheet and switching of the themes |

The font is [Recursive](https://www.recursive.design/): `displayFont()` for headings, `bodyFont()` for texts and
`monoFont()` for symbols, words and grammars (`@DisplayFont`, `@BodyFont` and `@MonoFont` in style sheets). Characters it
does not have, e.g. Σ and ε, come from the fonts of the system. SVG exports do not use it, because other computers do not
have it.

## Changing themes

The program starts with the light variant of Classic. The picker offers light, dark and the setting of the system, and the
moon or sun button switches between light and dark. The choices are kept in the storage file under the keys `colorTheme`
(`classic`, `chalkboard`, `blueprint` or `arcade`) and `theme` (`light`, `dark` or `system`). Open editors change at once.
Exported pictures (PNG and SVG) are always light, because they are meant for documents; they use the colours of the chosen
theme.

For changes to the source code:

- `src/gui/colors.h` is a table of all colours with a light and a dark value for each theme. `color::Text()` returns the
  current one.
- `themeLook()` in `src/gui/theme.cpp` decides whether lines are drawn by hand and which pattern is behind diagrams,
  `displayFont()` which font headings have.
- A new theme needs a value in `ColorTheme` and `AllColorThemes`, a column in the table, its name in `ColorsNames`, cases
  in the two functions above and in `src/app/themepicker.cpp`, and texts in `resources/i18n`. The test `colorThemes` checks
  the contrast of the most important colours.
- Style sheets name colours, e.g. `setThemedStyle(widget, "color: @Text;")`, and are updated when the theme changes. A name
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
| `src/gui` | Theme, drawing helpers, dialogs, document lists and syntax diagrams shared by the modules |
| `src/modules/*` | One directory per module |
| `src/app` | Main window, start page and navigation |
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
- The design is new, see "User interface".
- Documents are stored in one JSON file in the user's application data directory. A damaged file is kept as a copy.

## Licence

MIT like the original, see `LICENSE`. Other components are listed in `THIRD_PARTY.md`.
