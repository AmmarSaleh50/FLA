# Third-party components

| Component | Use | Licence |
|---|---|---|
| [FLACI](https://github.com/gitmh/FLACI), Copyright (c) 2023 gitmh | The original program: algorithms, texts | MIT, see `LICENSE` |
| [Qt 6](https://www.qt.io) | User interface (linked dynamically) | LGPL 3, see `licenses/LGPL-3.0.txt` and `licenses/GPL-3.0.txt` |
| [Jison](https://github.com/zaach/jison), Zachary Carter | `src/modules/grammars/lalrtree.cpp` builds its table like Jison; `resources/tables` and the messages in `src/core/lr.cpp` come from it | MIT |
| [earley-parser-js](https://github.com/lagodiuk/earley-parser-js) | `src/modules/grammars/earley.*` is a modified C++ port of FLACI's adapted version | Apache 2.0, see `licenses/earley-parser-js.txt` |
| [Recursive 1.085](https://github.com/arrowtype/recursive) | Font of the user interface, six of its static cuts | SIL OFL 1.1, see `licenses/recursive.txt` |
| [Font Awesome 4.6.3](https://fontawesome.com/v4/) | Icon font | SIL OFL 1.1 |

## Libraries in the downloads

The downloads contain unmodified libraries as separate files. They can be replaced by other builds of the same library.

| Library | Files | Licence and source code |
|---|---|---|
| Qt 6.8.3 | `Qt6*.dll`, `libQt6*.so*`, `plugins` | LGPL 3. [Source code](https://download.qt.io/archive/qt/6.8/6.8.3/single/), [components used in Qt](https://doc.qt.io/qt-6.8/licenses-used-in-qt.html) |
| ICU (Linux) | `libicu*.so*` | [Unicode licence](https://github.com/unicode-org/icu/blob/main/LICENSE) |
| xcb-util libraries (Linux) | `libxcb-*.so*` | [MIT](https://gitlab.freedesktop.org/xorg/lib) |
| GCC runtime (Windows) | `libgcc_s_seh-1.dll`, `libstdc++-6.dll` | GPL 3 with the GCC Runtime Library Exception, see `licenses/GPL-3.0.txt` and `licenses/GCC-runtime-exception.txt`. [Source code](https://gcc.gnu.org/) |
| winpthreads (Windows) | `libwinpthread-1.dll` | MIT and BSD, see `licenses/winpthreads.txt` |
| Direct3D compiler (Windows) | `D3Dcompiler_47.dll` | Microsoft, redistributable part of the Windows SDK |
