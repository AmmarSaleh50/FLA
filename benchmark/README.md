# Comparison with the Electron version

Measured on 22 December 2026: Core i9-13900HX, 32 GB, Windows 11, mains power, other programs running. C++ release build
(MinGW 13.1, Qt 6.8.3) and the original (`dd4a8ce`) in Electron 33.2.1.

- Start: from starting the process until the first page is shown, 12 starts, files already in the cache of the system.
  Modules: first opening, 7 processes.
- The speed of this notebook varies. Earlier the same day both programs were about a third faster (start: 412 ms and
  697 ms), with similar ratios. Only compare numbers within a row.
- The C++ start and module times come from `flaci_benchmark`, which creates the same window as the program.
- Algorithms: median of 7 processes. "First" is the first call in a process, "repeated" a loop in which V8 has optimised
  the code. The automatic layout of automata is switched off in both. "Same result" compares a summary (number of states,
  length of the text, or value).
- Running a parser includes the start of a new JavaScript engine in C++, as in the program.
- Memory and processor time: the real programs, 30 s after the start, 3 runs, sum of all processes.

| Milliseconds, median (range) | C++ | Electron |
| --- | --- | --- |
| Start until the first page is visible | 633 (626–689) | 1025 (1004–1156) |
| … without the scripts from the internet |  | 935 (888–1010) |
| Open module automata | 5.42 (4.73–6.95) | 67 (65–70) |
| Open module compilers | 5.21 (4.73–6.62) | 37 (33–39) |
| Open module grammars | 30 (26–30) | 52 (48–60) |
| Open module languages | 48 (47–52) | 92 (85–95) |
| Open module regexp | 253 (238–272) | 88 (82–94) |

| Milliseconds | C++ first | Electron first | C++ repeated | Electron repeated | same result |
| --- | --- | --- | --- | --- | --- |
| NFA to DFA (128 states) | 0.75 | 1.90 | 0.51 | 0.16 | true |
| Minimise DFA (40 states) | 0.10 | 1.50 | 0.06 | 0.10 | true |
| Automaton to regular expression (5 states) | 0.15 | 5.20 | 0.08 | 2.73 | true |
| Regular expression to NFA | 1.07 | 2.60 | 0.54 | 0.34 | true |
| Grammar to Chomsky normal form | 59 | 21 | 52 | 8.92 | true |
| LL(1) check (31 rules) | 1.67 | 0.90 | 1.28 | 0.40 | true |
| Earley parse (49 tokens) | 0.21 | 2.40 | 0.20 | 1.11 | true |
| Generate LALR(1) parser, small | 3.53 | 3.70 | 1.25 | 0.19 | true |
| Generate LALR(1) parser, largest preset | 1.44 | 0.50 | 1.44 | 0.08 | true |
| Generate LALR(1) parser, 15 operator levels | 5.30 | 6.30 | 4.21 | 3.94 | true |
| Run generated parser, 10 terms | 16 | 0.80 | 14 | 0.04 | true |
| Run generated parser, 5000 terms | 324 | 9.60 | 349 | 9.96 | true |

| Idle on the first page | C++ | Electron |
| --- | --- | --- |
| Processes | 1.00 (1.00–1.00) | 4.00 (4.00–4.00) |
| Private working set (MB) | 31 (28–39) | 100 (100–102) |
| Committed memory (MB) | 36 (33–44) | 225 (225–227) |
| Processor time (ms per s) | 0.00 (0.00–0.00) | 13 (9–16) |

| Size on disk (MB) | C++ | Electron |
| --- | --- | --- |
| Program with everything it needs | 57 | 286 (Electron 269, FLACI 17) |

## Repeat

```sh
cmake --build build --target flaci_benchmark
node benchmark/run.js <FLACI checkout with node_modules/electron> build/flaci_benchmark dist/bin/flaci <temporary directory>
```

`run.js` works on Windows only. Windows of both programs open during the measurement.
