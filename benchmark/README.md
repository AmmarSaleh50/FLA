# Comparison with the Electron version

Measured on 22 December 2026: Core i9-13900HX, 32 GB, Windows 11, mains power, other programs running. C++ release build
(MinGW 13.1, Qt 6.8.3) and the original (`dd4a8ce`) in Electron 33.2.1.

- Start: from starting the process until the first page is shown, 12 starts, files already in the cache of the system.
  Modules: first opening, 7 processes.
- The speed of this notebook varies by a factor of up to three with the other programs. Only compare numbers within a row.
- The C++ start and module times come from `flaci_benchmark`, which creates the same window as the program.
- Algorithms: median of 7 processes. "First" is the first call in a process, "repeated" a loop in which V8 has optimised
  the code. The automatic layout of automata is switched off in both. "Same result" compares a summary (number of states,
  length of the text, or value).
- Running a parser includes the start of a new JavaScript engine in C++, as in the program.
- Memory and processor time: the real programs, 30 s after the start, 3 runs, sum of all processes.

[SPEED.md](SPEED.md) describes how the slowest parts of the first C++ version were made faster.

| Milliseconds, median (range) | C++ | Electron |
| --- | --- | --- |
| Start until the first page is visible | 612 (575–720) | 892 (815–958) |
| … without the scripts from the internet |  | 876 (811–921) |
| Open module automata | 11 (9–14) | 71 (67–74) |
| Open module compilers | 11 (10–17) | 37 (36–39) |
| Open module grammars | 22 (20–25) | 54 (49–55) |
| Open module languages | 35 (33–40) | 88 (81–95) |
| Open module regexp | 27 (24–29) | 89 (86–97) |

| Milliseconds | C++ first | Electron first | C++ repeated | Electron repeated | same result |
| --- | --- | --- | --- | --- | --- |
| NFA to DFA (128 states) | 0.73 | 1.90 | 0.53 | 0.16 | true |
| Minimise DFA (40 states) | 0.11 | 1.40 | 0.07 | 0.11 | true |
| Automaton to regular expression (5 states) | 0.15 | 4.80 | 0.10 | 2.69 | true |
| Regular expression to NFA | 0.82 | 2.60 | 0.24 | 0.33 | true |
| Grammar to Chomsky normal form | 5.84 | 21 | 4.03 | 8.99 | true |
| LL(1) check (31 rules) | 0.32 | 0.90 | 0.34 | 0.43 | true |
| Earley parse (49 tokens) | 0.19 | 2.50 | 0.17 | 1.24 | true |
| Generate LALR(1) parser, small | 3.18 | 3.40 | 1.32 | 0.20 | true |
| Generate LALR(1) parser, largest preset | 1.61 | 0.50 | 1.27 | 0.08 | true |
| Generate LALR(1) parser, 15 operator levels | 3.63 | 6.60 | 4.26 | 4.11 | true |
| Run generated parser, 10 terms | 5.74 | 0.80 | 4.28 | 0.04 | true |
| Run generated parser, 5000 terms | 19 | 9.00 | 24 | 10 | true |

| Idle on the first page | C++ | Electron |
| --- | --- | --- |
| Processes | 1.00 (1.00–1.00) | 4.00 (4.00–4.00) |
| Private working set (MB) | 39 (33–39) | 101 (99–101) |
| Committed memory (MB) | 43 (38–44) | 226 (225–227) |
| Processor time (ms per s) | 0.78 (0.00–0.78) | 13 (12–25) |

| Size on disk (MB) | C++ | Electron |
| --- | --- | --- |
| Program with everything it needs | 57 | 286 (Electron 269, FLACI 17) |

## Repeat

```sh
cmake --build build --target flaci_benchmark
node benchmark/run.js <FLACI checkout with node_modules/electron> build/flaci_benchmark dist/bin/flaci <temporary directory>
```

`run.js` works on Windows only. Windows of both programs open during the measurement.
