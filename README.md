# FLA

[![Debian 13](https://img.shields.io/github/actions/workflow/status/AmmarSaleh50/FLA/debian-13.yml?branch=main&label=Debian%2013&logo=debian&logoColor=white)](https://github.com/AmmarSaleh50/FLA/actions/workflows/debian-13.yml)
[![Ubuntu 24.04](https://img.shields.io/github/actions/workflow/status/AmmarSaleh50/FLA/ubuntu-24.04.yml?branch=main&label=Ubuntu%2024.04&logo=ubuntu&logoColor=white)](https://github.com/AmmarSaleh50/FLA/actions/workflows/ubuntu-24.04.yml)
[![Ubuntu 26.04](https://img.shields.io/github/actions/workflow/status/AmmarSaleh50/FLA/ubuntu-26.04.yml?branch=main&label=Ubuntu%2026.04&logo=ubuntu&logoColor=white)](https://github.com/AmmarSaleh50/FLA/actions/workflows/ubuntu-26.04.yml)
[![Fedora](https://img.shields.io/github/actions/workflow/status/AmmarSaleh50/FLA/fedora.yml?branch=main&label=Fedora&logo=fedora&logoColor=white)](https://github.com/AmmarSaleh50/FLA/actions/workflows/fedora.yml)
[![Arch Linux](https://img.shields.io/github/actions/workflow/status/AmmarSaleh50/FLA/arch.yml?branch=main&label=Arch%20Linux&logo=archlinux&logoColor=white)](https://github.com/AmmarSaleh50/FLA/actions/workflows/arch.yml)
[![Windows](https://img.shields.io/github/actions/workflow/status/AmmarSaleh50/FLA/windows.yml?branch=main&label=Windows&logo=data%3Aimage%2Fsvg%2Bxml%3Bbase64%2CPHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHZpZXdCb3g9IjAgMCAyNCAyNCI%2BPHBhdGggZmlsbD0iI2ZmZiIgZD0iTTEgMWgxMHYxMEgxek0xMyAxaDEwdjEwSDEzek0xIDEzaDEwdjEwSDF6TTEzIDEzaDEwdjEwSDEzeiIvPjwvc3ZnPg%3D%3D)](https://github.com/AmmarSaleh50/FLA/actions/workflows/windows.yml)
[![macOS](https://img.shields.io/github/actions/workflow/status/AmmarSaleh50/FLA/macos.yml?branch=main&label=macOS&logo=apple&logoColor=white)](https://github.com/AmmarSaleh50/FLA/actions/workflows/macos.yml)

**F**ormal **L**anguages and **A**utomata: a native C++23/Qt 6 port of the theory part of
[FLACI](https://github.com/gitmh/FLACI), the learning environment by Michael Hielscher. Ported from commit `dd4a8ce`.

The C and I of FLACI, compilers and interpreters, are not part of this program. Their state on the start page
opens [Crafting Interpreters](https://craftinginterpreters.com/) by Robert Nystrom in the browser. The program
asks before, until "Don't ask again" is checked (key `openWebsite` in the storage file).

## Download

The [latest release](https://github.com/AmmarSaleh50/FLA/releases/latest) has the program ready to use. Nothing has to be installed.

- **Windows** 10 and 11: unpack `FLA-…-windows.zip` and start `bin\fla.exe`. The program is not signed, so Windows may show
  "Windows protected your PC". Click *More info* and *Run anyway*.
- **Linux** (64-bit x86, Ubuntu 24.04, Debian 13 or newer, Fedora, Arch Linux): unpack `FLA-…-linux-x86_64.tar.gz` and start
  `bin/fla`.
- **macOS**: there is no download yet, see [Build](#macos).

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

## Modules

| Module | What it does |
|---|---|
| Formal languages | Alphabets, words, sets of words and languages, with examples to click |
| Regular expressions | Explanations and tasks, syntax diagrams, comparison, random words, conversion to automata and grammars |
| Context-free grammars | Text and syntax diagram editor, parse trees, derivations, LL(1) check, normal forms, conversions |
| Abstract automata | DFA, NFA, Mealy, Moore, pushdown automata and Turing machines: editing, simulation, transformations, export |

The user interface is available in English and German.

FLA began as a complete port of FLACI. The last version with the compiler module, which runs JavaScript, is in the history:
[commit `0c56bbc`](https://github.com/AmmarSaleh50/FLA/tree/0c56bbc). The [comparison with the Electron version](https://github.com/AmmarSaleh50/FLA/blob/0c56bbc/benchmark/README.md)
was measured with it. FLA took 42 MB on disk, the complete port 57 MB and the Electron version 286 MB.

## Build

FLA needs CMake 3.21, Ninja, a compiler with C++23 (GCC 13 or later) and Qt 6.5 or later with the modules Core, Gui, Widgets,
Svg and Test. The program contains no JavaScript and no JavaScript engine.

| System | Built and tested |
|---|---|
| [Linux](#linux) | Debian 13, Ubuntu 24.04 and 26.04, Fedora, Arch Linux |
| [Windows](#windows) | Windows 11 with MinGW 13.1 |
| [macOS](#macos) | macOS 26 on Apple silicon with Apple Clang 21 and the Qt of Homebrew |

### Linux

**1. Install the tools and Qt.**

Debian 13, Ubuntu 26.04 or later:

```sh
sudo apt update
sudo apt install git cmake ninja-build g++ qt6-base-dev qt6-svg-dev
```

Fedora:

```sh
sudo dnf install git cmake ninja-build gcc-c++ qt6-qtbase-devel qt6-qtsvg-devel
```

Arch Linux:

```sh
sudo pacman -Syu --needed git cmake ninja gcc qt6-base qt6-svg
```

Ubuntu 24.04 only has Qt 6.4, which is too old. Download Qt 6.8 into your home directory with
[aqtinstall](https://github.com/miurahr/aqtinstall) instead (no account needed):

```sh
sudo apt update
sudo apt install git cmake ninja-build g++ pipx libgl-dev libegl1 libglib2.0-0 libdbus-1-3 \
    libwayland-cursor0 libwayland-egl1 libxcb-cursor0 libxcb-icccm4 libxcb-keysyms1 \
    libxcb-shape0 libxcb-xkb1 libxkbcommon-x11-0
pipx run --spec aqtinstall aqt install-qt linux desktop 6.8.3 linux_gcc_64 -O ~/Qt
```

**2. Build and start FLA.**

```sh
git clone https://github.com/AmmarSaleh50/FLA.git
cd FLA
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/fla
```

With the downloaded Qt (Ubuntu 24.04) the third command is:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$HOME/Qt/6.8.3/gcc_64
```

`cmake --install build --prefix dist` makes a directory with the program and its Qt libraries. This is only useful with the
downloaded Qt. With the Qt of the system, start the program in `build`.

### Windows

All commands are for PowerShell.

**1. Install the tools**, then open a new PowerShell window:

```powershell
winget install Git.Git
winget install Kitware.CMake
winget install Ninja-build.Ninja
winget install Python.Python.3.13
```

**2. Download Qt and its compiler** to `C:\Qt` with [aqtinstall](https://github.com/miurahr/aqtinstall) (no account needed):

```powershell
py -m pip install aqtinstall
py -m aqt install-qt windows desktop 6.8.3 win64_mingw -O C:\Qt
py -m aqt install-tool windows desktop tools_mingw1310 qt.tools.win64_mingw1310 -O C:\Qt
```

The [installer of Qt](https://www.qt.io/download-qt-installer-oss) works as well. Choose *MinGW 64-bit* of Qt 6.8 and
*MinGW 13.1.0 64-bit* under *Build Tools* there.

**3. Build FLA.** The first line is needed again in every new window:

```powershell
$env:Path = "C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;$env:Path"
git clone https://github.com/AmmarSaleh50/FLA.git
cd FLA
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64" "-DCMAKE_CXX_COMPILER=g++"
cmake --build build
cmake --install build --prefix dist
```

**4. Start it** with `.\dist\bin\fla.exe` or a double click on that file. The directory `dist` contains everything the
program needs and can be copied to other computers.

### macOS

**1. Install the tools.** Qt needs [Xcode](https://apps.apple.com/app/xcode/id497799835) 16 or later. The rest comes from
[Homebrew](https://brew.sh):

```sh
brew install git cmake ninja qtbase qtsvg
```

**2. Build and start FLA.**

```sh
git clone https://github.com/AmmarSaleh50/FLA.git
cd FLA
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix)"
cmake --build build
open build/fla.app
```

### Tests

```sh
ctest --test-dir build -j 4 --output-on-failure
```

The tests open windows. On Linux without a screen, set `QT_QPA_PLATFORM=offscreen` before.

### Build check

After every push and for every pull request, GitHub builds FLA with the commands above, runs the tests and starts the program,
on each system separately. The badges at the top show the results for `main`: a red one means that FLA does not build or a test
fails on that system. A click on it leads to the logs.

GitHub does not always have a free Mac, so the check for macOS also runs every night. If its badge is red, the reason may only be
that no Mac was available.

The checks are defined in `.github/workflows`, one file for each system. Debian, Ubuntu 26.04, Fedora and Arch Linux share the
steps in `linux.yml`. When a command of this section changes, change it there too.

### Release

Set the version in `CMakeLists.txt`, describe the changes in `docs/releases/<version>.md` and push a tag such as `v1.0.0`.
`.github/workflows/release.yml` builds the downloads, runs the tests, starts the Linux version on four distributions and
creates a draft of the release. The draft becomes public with *Publish release* on GitHub.

### If something goes wrong

| Message | Solution |
|---|---|
| `Could not find a package configuration file provided by "Qt6"` | Qt or its development packages are missing, or `CMAKE_PREFIX_PATH` is wrong. It must be the directory that contains `lib/cmake/Qt6`. |
| `Could not find a configuration file for package "Qt6" that is compatible with requested version "6.5"` | The Qt of the system is too old. Use the steps for Ubuntu 24.04. |
| `error while loading shared libraries` or `no Qt platform plugin could be initialized` (Linux) | Install the `lib…` packages listed for Ubuntu 24.04. |
| `Qt6Core.dll was not found` (Windows) | Start `dist\bin\fla.exe`, not the file in `build`. |
| Errors after changing the compiler or Qt | Delete the directory `build` and start again with `cmake -S . -B build …`. |

## Command line

```
fla [--module languages|regexp|grammars|automata] [--lang en|de]
    [--storage file.json] [--screenshot picture.png] [file.json]
```

`file.json` is an exported item that is opened in the module given with `--module`.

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

## No connection to the internet

FLA works completely offline. It has no network code, does not use the network module of Qt and sends nothing. Everything is
stored on this computer. To share an item, save it as a file, which others open with the folder button.

Unlike FLACI, it therefore has no accounts, no published items and no web links. Links to websites open in the browser, and only
after a click. The version that used the server of flaci.com is in the history:
[commit `5f0963d`](https://github.com/AmmarSaleh50/FLA/tree/5f0963d).

## Source code

| Directory | Content |
|---|---|
| `src/core` | Algorithms without user interface: automata, grammars, LR tables, regular expressions, storage, translations |
| `src/gui` | Theme, drawing helpers, dialogs, document lists and syntax diagrams shared by the modules |
| `src/modules/*` | One directory per module |
| `src/app` | Main window, start page and navigation |
| `tests` | See below |

## Tests

The algorithms are compared with the original: the `.json` files in the test directories contain results of the original
JavaScript, which the C++ tests have to reproduce. The scripts that recorded them are in [commit `0c56bbc`](https://github.com/AmmarSaleh50/FLA/tree/0c56bbc/tests). The user
interface has Qt tests, and `tests/app` runs the whole program. With `FLACI_SCREENSHOTS=<directory>` most of them save
pictures of the user interface.

## Pages whose templates are missing in the original repository

- **Translation:** in the language menu. The original saves the texts on the web server for everyone. Here they are stored on
  this computer, used by the program and can be saved as a file, because the texts of this port differ from those of the
  website.
- **Book:** the website has no such page either and shows the start page. The description that exists in the texts is shown.

## Differences from the original

Words with too many parse trees get a single one from an LALR(1) parser, as in the original. The original generates JavaScript
for it, here the table is used directly. This also works for terminals containing `\`.

The program uses the same storage file as the complete port. T-diagrams and compilers in it are kept, but not shown.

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
