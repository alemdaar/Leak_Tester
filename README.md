# Leak Tester 🔍

A lightweight memory leak detector for C projects. Compiles your code against
a tracker shim and reports every `malloc` that wasn't freed, every double-free,
and every invalid free — with the exact file, line, and function for each.

---

## How it works

The tester uses **macro interception**: a tiny header (`tracker.h`) is
prepended to every `.c` file in a copy of your repo, redefining `malloc`,
`free`, `calloc`, `realloc`, and `strdup` to wrapper functions that log every
call before delegating to the real libc functions.

```c
#define malloc(size) lt_malloc((size), __FILE__, __LINE__, __func__)
```

The wrappers write a structured log to a dedicated file descriptor. After your
program exits, the analyzer reads the log, matches each `ALLOC` to its `FREE`,
and reports anything that didn't pair up — with the original file, line, and
function recorded automatically by the C preprocessor.

Your source code is **never modified**. All work happens in `/tmp/lt_repo/`.

---

## Build

```sh
make
```

Produces `./leak-tester`.

---

## Usage

```sh
./leak-tester <repo_path> [program args...]
```

- **repo_path** — path to the C project you want to test (must contain a Makefile with a `NAME = ...` line)
- **program args** — arguments to pass to the user's program

### Examples

```sh
./leak-tester ~/projects/push_swap 3 1 4 1 5 9 2 6
./leak-tester ~/projects/get_next_line
./leak-tester ./my_calculator 2 + 2
```

---

## Sample output

```
[leak-tester] source repo: /tmp/test_project
[leak-tester] tmp repo:    /tmp/lt_repo
[leak-tester] copying source files...
[leak-tester] binary name: my_program
[leak-tester] building...
[leak-tester] running: /tmp/lt_repo/my_program
[leak-tester] ── program output ──
good: hello
leak1: this is leaked
leak2: leaked in helper
[leak-tester] ── program done ──

========== LEAK TESTER REPORT ==========

✗ 2 unfreed allocation(s) — 80 byte(s) leaked:
   0x55cc2393e310  (30 bytes)  allocated at helper.c:8  in make_leak()
   0x55cc2393e2d0  (50 bytes)  allocated at main.c:16  in main()

✗ 1 double-free(s):
   0x55cc2393d2a0  freed again at main.c:27  in main()

========================================
```

---

## What it catches

| Category | Description |
|----------|-------------|
| **Leaks** | Allocations with no matching `free` by program exit |
| **Double frees** | `free()` called twice on the same address |
| **Invalid frees** | `free()` called on an address that was never `malloc`'d |

Tracks: `malloc`, `calloc`, `realloc`, `strdup`, `free`.

---

## How it works internally

1. Copies all `.c` and `.h` files from the user's repo into `/tmp/lt_repo/` (flattened — nested folders are merged).
2. Prepends `#include "tracker.h"` to every `.c` file.
3. Drops in `tracker.h` and `tracker.c`.
4. Generates a Makefile that picks up every `.c` and builds the binary with the user's `NAME` value preserved.
5. Builds the tmp repo.
6. Opens `/tmp/lt_log.txt` and sets `LT_LOG_FD` env var so the tracker writes there.
7. Forks and execs the built binary with the user's program args.
8. After the binary exits, parses the log and reports.

---

## Project structure

```
lt/
├── Makefile           # Builds the tester
├── lt.h               # Shared header
├── tester.c           # Orchestrator (copy, build, run)
├── analyzer.c         # Log parser and reporter
├── tracker.h          # Header injected into user files
├── tracker.c          # Wrapper implementations
└── README.md
```

---

## Limitations

- The user's Makefile is **not** used directly — we generate our own with `$(wildcard *.c)` and `CFLAGS = -w` to ensure the tracker plays well with any project layout. Only the `NAME =` line is honored.
- Source files are flattened into one directory, so two `.c` files with the same name in different subdirectories will collide. (For most 42 projects this isn't an issue.)
- The tracker only intercepts the libc functions listed above. If the user's code calls `malloc` via a custom wrapper that isn't `#include`ing `tracker.h`, those won't be tracked. (Adding the include + recompile catches them.)
- Linux only (uses `/proc/self/exe` to locate tracker files; the macOS fallback uses `argv[0]`).

---

## Author

Oussama Hassouni · 1337 / 42 Network
