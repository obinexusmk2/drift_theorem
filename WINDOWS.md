# OBINexus MAG — Windows Build Guide
Nnamdi M. Okpala — OBINexus Computing

## Problem: `make` fails with "syntax of the command is incorrect"

Root cause: the original Makefile used `mkdir -p` and `rm -f` which are
Unix-only. The fixed Makefile uses `powershell -NoProfile -Command` for
directory creation and file removal, so it works from cmd.exe and PowerShell.

---

## Which GCC do I need?

The source uses POSIX APIs (`sys/socket.h`, `sys/un.h`, `usleep`, `SIGPIPE`,
`clock_gettime`) that standard MinGW does **not** include.

| Toolchain           | Works? | Notes                              |
|---------------------|--------|------------------------------------|
| MSYS2 GCC           | YES    | Full POSIX. Recommended.           |
| WSL (Ubuntu/Debian) | YES    | Native Linux inside Windows.       |
| Cygwin GCC          | YES    | Full POSIX compat layer.           |
| MinGW-w64 (bare)    | NO     | Missing sys/socket.h, usleep, etc. |
| conda default GCC   | NO     | Same as MinGW — no POSIX layer.    |

---

## Recommended: MSYS2 (fastest path)

1. Download MSYS2 from https://www.msys2.org
2. Open the **MSYS2 UCRT64** terminal (not PowerShell, not cmd)
3. Install GCC and make:

```bash
pacman -S mingw-w64-ucrt-x86_64-gcc make
```

4. Navigate to your project:

```bash
cd /c/Users/OBINexus/Workspace/codec/mag
make
```

Binaries will appear in `build/bin/` as `alpha.exe`, `bravo.exe`, `charlie.exe`.

---

## Running the system (3 terminals)

Open three MSYS2 UCRT64 terminals in `codec/mag/`:

**Terminal 1 — Bravo (Polo, receiver — must start first):**
```bash
./build/bin/bravo.exe
```

**Terminal 2 — Alpha (Marco, transmitter):**
```bash
./build/bin/alpha.exe
```

**Terminal 3 — Charlie (verifier REPL, any time):**
```bash
./build/bin/charlie.exe
charlie> calc 5 3 50 0 0 0
charlie> replay
charlie> trinary -0.15 0.1 0.1
charlie> quit
```

---

## What each binary does

- **alpha.exe** — Marco (transmitter). Simulates spring-physics drone at 50m
  altitude, 0.5kg payload. Broadcasts MagPackets at 10Hz via Unix socket.
  Logs all frames to `/tmp/mag_drift.log`.

- **bravo.exe** — Polo (receiver). Listens on socket. Shows real-time
  colour-coded drift state: green=approach, red=separation, yellow=angular,
  cyan=stable. Prints statistics every 50 frames.

- **charlie.exe** — Verifier REPL. Computes drift theorem calculations
  interactively. `replay` command re-reads Alpha's log and verifies every
  frame independently using the theorem. Trinary state: -1/0/+1.

---

## Quick self-test (no alpha/bravo needed)

```bash
echo "calc 5 3 50 0 0 0" | ./build/bin/charlie.exe
echo "radial 10.5 10.0 0.1" | ./build/bin/charlie.exe
echo "trinary 0.15 0.1 0.1" | ./build/bin/charlie.exe
```
