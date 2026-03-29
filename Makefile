# ═══════════════════════════════════════════════════════════
# OBINexus MAG — Makefile  (cross-platform: Linux + Windows)
# Nnamdi M. Okpala — OBINexus Computing
#
# Toolchain: nlink → polybuild
# Targets:
#   all      — build alpha, bravo, charlie
#   alpha    — transmitter (Marco)
#   bravo    — receiver   (Polo)
#   charlie  — verifier REPL
#   clean    — remove build artefacts
#   run-demo — run charlie in REPL mode
# ═══════════════════════════════════════════════════════════

# ─── OS detection ────────────────────────────────────────
ifeq ($(OS),Windows_NT)
    # Windows: .exe suffix, PowerShell for fs ops, Winsock for time
    EXE        := .exe
    MKDIR_DIRS  = powershell -NoProfile -Command \
                  "New-Item -ItemType Directory -Force -Path \
                  'build/bin','logs' | Out-Null"
    RM_BINS     = powershell -NoProfile -Command \
                  "Remove-Item -Force -ErrorAction SilentlyContinue \
                  'build/bin/alpha.exe','build/bin/bravo.exe', \
                  'build/bin/charlie.exe','build/bin/mag.o'"
    RM_LOG      = powershell -NoProfile -Command \
                  "Remove-Item -Force -ErrorAction SilentlyContinue \
                  'C:/tmp/mag_drift.log'"
    # MinGW needs -lws2_32 for GetTickCount64 and Windows timers
    EXTRA_LIBS  = -lws2_32
else
    EXE         :=
    MKDIR_DIRS  = mkdir -p $(BINDIR) $(LOGDIR)
    RM_BINS     = rm -f $(LIB_OBJ) $(ALPHA_BIN) $(BRAVO_BIN) $(CHARLIE_BIN)
    RM_LOG      = rm -f /tmp/mag_drift.log
    EXTRA_LIBS  =
endif

# ─── compiler ────────────────────────────────────────────
CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -O2 -g \
          -I$(INCDIR) \
          -D_POSIX_C_SOURCE=200112L \
          -D_GNU_SOURCE

LDFLAGS = -lm $(EXTRA_LIBS)

# ─── directory layout ────────────────────────────────────
INCDIR  = include
SRCDIR  = src
BINDIR  = build/bin
LOGDIR  = logs

# ─── library ─────────────────────────────────────────────
LIB_SRC = $(SRCDIR)/lib/mag.c
LIB_OBJ = $(BINDIR)/mag.o

# ─── sources ─────────────────────────────────────────────
ALPHA_SRC   = $(SRCDIR)/alpha/main.c
BRAVO_SRC   = $(SRCDIR)/bravo/main.c
CHARLIE_SRC = $(SRCDIR)/charlie/main.c

# ─── binary targets (with .exe on Windows) ───────────────
ALPHA_BIN   = $(BINDIR)/alpha$(EXE)
BRAVO_BIN   = $(BINDIR)/bravo$(EXE)
CHARLIE_BIN = $(BINDIR)/charlie$(EXE)

# ─────────────────────────────────────────────────────────
.PHONY: all alpha bravo charlie clean run-demo dirs test

all: dirs $(ALPHA_BIN) $(BRAVO_BIN) $(CHARLIE_BIN)
	@echo OBINexus MAG -- Build Complete
	@echo ==========================================
	@echo   bravo$(EXE)   -- start first  - Polo receiver
	@echo   alpha$(EXE)   -- start second - Marco transmitter
	@echo   charlie$(EXE) -- verifier REPL
	@echo ==========================================

# ─── create output directories ───────────────────────────
dirs:
	@$(MKDIR_DIRS)

# ─── shared library object ───────────────────────────────
$(LIB_OBJ): $(LIB_SRC) $(INCDIR)/lib/mag.h | dirs
	$(CC) $(CFLAGS) -c $< -o $@

# ─── alpha (Marco transmitter) ───────────────────────────
alpha: dirs $(ALPHA_BIN)

$(ALPHA_BIN): $(ALPHA_SRC) $(LIB_OBJ) $(INCDIR)/lib/mag.h
	$(CC) $(CFLAGS) $(ALPHA_SRC) $(LIB_OBJ) -o $@ $(LDFLAGS)
	@echo [BUILD] alpha done

# ─── bravo (Polo receiver) ───────────────────────────────
bravo: dirs $(BRAVO_BIN)

$(BRAVO_BIN): $(BRAVO_SRC) $(LIB_OBJ) $(INCDIR)/lib/mag.h
	$(CC) $(CFLAGS) $(BRAVO_SRC) $(LIB_OBJ) -o $@ $(LDFLAGS)
	@echo [BUILD] bravo done

# ─── charlie (verifier REPL) ─────────────────────────────
charlie: dirs $(CHARLIE_BIN)

$(CHARLIE_BIN): $(CHARLIE_SRC) $(LIB_OBJ) $(INCDIR)/lib/mag.h
	$(CC) $(CFLAGS) $(CHARLIE_SRC) $(LIB_OBJ) -o $@ $(LDFLAGS)
	@echo [BUILD] charlie done

# ─── clean ───────────────────────────────────────────────
clean:
	@$(RM_BINS)
	@$(RM_LOG)
	@echo [CLEAN] artefacts removed.

# ─── run charlie REPL ────────────────────────────────────
run-demo: $(CHARLIE_BIN)
	@echo Starting Charlie REPL...
	$(CHARLIE_BIN)

# ─── self-test (charlie only, no socket needed) ──────────
test: $(CHARLIE_BIN)
	@echo Running self-test via Charlie...
	@echo calc 5 3 50 0 0 0 | $(CHARLIE_BIN)
