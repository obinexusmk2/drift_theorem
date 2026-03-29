/*
 * bravo/main.c — OBINexus MAG Bravo (Polo — Receiver)
 *
 * Bravo is the RECEIVER — the "Polo" of the Marco/Polo radio dish pair.
 * It tail-follows the shared log file written by Alpha (Marco), decoding
 * each MagPacket in real time and displaying colour-coded drift state.
 *
 * IPC mechanism: file tail-follow (like `tail -f` in C)
 *   - No sockets, no POSIX headers
 *   - Compiles cleanly on MinGW, MSYS2, Linux, WSL
 *   - Alpha writes → MAG_LOG_PATH → Bravo reads
 *
 * Colour coding (4 magnetic pole feedback loops):
 *   (++) SEPARATION → RED    — North-North repulsion
 *   (+-) APPROACH   → GREEN  — North-South attraction
 *   (-+) ANGULAR    → YELLOW — lateral sweep
 *   (--) STABLE     → CYAN   — locked position
 *
 * Nnamdi M. Okpala — OBINexus Computing
 */

#include "../../include/lib/mag.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>

/* ─── Windows vs POSIX ───────────────────────────────── */
#ifdef _WIN32
  #include <windows.h>
  static volatile int g_running = 1;
  static BOOL WINAPI console_handler(DWORD type) {
      (void)type;
      g_running = 0;
      return TRUE;
  }
#else
  #include <unistd.h>
  static volatile int g_running = 1;
  static void handle_signal(int sig) { (void)sig; g_running = 0; }
#endif

#define POLL_MS   80    /* tail-follow poll interval (ms) */

/* ─── banner ─────────────────────────────────────────── */
static void print_banner(void) {
    mag_print_header();
    printf("  BRAVO  (Polo -- Receiver)\n");
    printf("  IPC    : file tail-follow -> %s\n", MAG_LOG_PATH);
    printf("\n");
    printf("  Drift State Legend:\n");
    printf("    APPROACH    D_r < 0  -- target closing\n");
    printf("    SEPARATION  D_r > 0  -- target moving away\n");
    printf("    ANGULAR     w  > 0   -- lateral sweep\n");
    printf("    STABLE               -- locked position\n");
    printf("\n");
    printf("  Waiting for Alpha (Marco) to start...\n\n");
}

/* ─── display one standard calculation block ─────────── */
static void display_calcs(const MagPacket *p) {
    printf("\n");
    printf("  -- Standard Drift Calculations (SEQ #%u) --\n", p->seq);
    printf("  V(t) = P(t) - C(t) = [%.4f, %.4f, %.4f]\n",
           p->rel_vec.x, p->rel_vec.y, p->rel_vec.z);
    printf("  |V(t)| = %.6f m\n",        p->distance);
    printf("  D_r    = %+.6f m/s  (%s)\n",
           p->radial_drift,
           p->radial_drift < 0 ? "approaching" :
           p->radial_drift > 0 ? "separating"  : "stable");
    printf("  w      = %+.6f rad/s\n",   p->angular_drift);
    printf("  W(t)   = [%.4f, %.4f, %.4f]  (2/3 P + 1/3 prev)\n",
           p->weighted_obs.x, p->weighted_obs.y, p->weighted_obs.z);
    printf("  Work   = %.6f J\n",         p->work_joules);
    printf("  Tri    : %s\n",             trinary_name(p->trinary));
    printf("  Poles  : %s\n\n",           mag_pole_name(p->pole_state));
}

/* ─── main ───────────────────────────────────────────── */
int main(int argc, char *argv[]) {
    int verbose = (argc > 1 && strcmp(argv[1], "-v") == 0);

#ifdef _WIN32
    SetConsoleCtrlHandler(console_handler, TRUE);
    /* Enable ANSI colour in Windows 10+ terminal */
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD  dwMode = 0;
    GetConsoleMode(hOut, &dwMode);
    SetConsoleMode(hOut, dwMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
    signal(SIGINT,  handle_signal);
    signal(SIGTERM, handle_signal);
#endif

    print_banner();

    /* Wait for Alpha to create the log file */
    FILE *f = NULL;
    while (g_running && !f) {
        f = fopen(MAG_LOG_PATH, "r");
        if (!f) {
            printf("[bravo] Log not found yet -- retrying...\n");
            mag_sleep_ms(500);
        }
    }
    if (!f) return 0;

    printf("[bravo] Log opened. Tailing %s\n\n", MAG_LOG_PATH);

    /* Statistics */
    uint64_t total    = 0;
    uint64_t approach = 0, separate = 0, angular = 0, stable = 0;
    double   sum_dist = 0.0;
    double   sum_rad  = 0.0;

    MosaicMemory mosaic;
    mag_mosaic_init(&mosaic);

    char line[512];

    /* ── tail-follow loop ─────────────────────── */
    while (g_running) {
        /* Try to read the next line */
        if (fgets(line, sizeof(line), f)) {
            /* Clear EOF so next fgets tries again */
            clearerr(f);

            /* Skip comment / blank lines */
            if (line[0] == '#' || line[0] == '\n' || line[0] == '\r')
                continue;

            MagPacket pkt;
            if (!mag_packet_deserialize(line, &pkt)) continue;

            total++;
            sum_dist += pkt.distance;
            sum_rad  += pkt.radial_drift;

            /* Mosaic read operation */
            double mval;
            if (mag_mosaic_read(&mosaic, &mval))
                printf("[bravo] Mosaic flush -> Full Write #%d\n",
                       mosaic.full_writes);
            mag_mosaic_write(&mosaic, pkt.distance);

            /* Count states */
            switch (pkt.drift_state) {
                case DRIFT_STATE_APPROACH:   approach++; break;
                case DRIFT_STATE_SEPARATION: separate++; break;
                case DRIFT_STATE_ANGULAR:    angular++;  break;
                case DRIFT_STATE_STABLE:     stable++;   break;
            }

            /* Colour-coded real-time output */
            const char *col = mag_drift_color(pkt.drift_state);
            printf("[bravo #%-5u] t=%7.3fs  "
                   "|V|=%7.3fm  "
                   "D_r=%+7.4f  "
                   "w=%+7.4f  "
                   "%s%-14s\033[0m  "
                   "T:%+d  %s\n",
                   pkt.seq,
                   pkt.timestamp,
                   pkt.distance,
                   pkt.radial_drift,
                   pkt.angular_drift,
                   col,
                   DRIFT_STATE_NAMES[pkt.drift_state],
                   (int)pkt.trinary,
                   mag_pole_name(pkt.pole_state));

            /* Verbose: full calcs every 10 frames */
            if (verbose && pkt.seq % 10 == 0)
                display_calcs(&pkt);

            /* Summary every 50 frames */
            if (total % 50 == 0) {
                printf("\n  -- Bravo Statistics (%" PRIu64 " frames) --\n",
                       total);
                printf("  Avg |V(t)| : %.4f m\n",
                       sum_dist / (double)total);
                printf("  Avg D_r    : %+.4f m/s\n",
                       sum_rad / (double)total);
                printf("  Approach=%" PRIu64 " Sep=%" PRIu64
                       " Angular=%" PRIu64 " Stable=%" PRIu64 "\n",
                       approach, separate, angular, stable);
                mag_mosaic_print(&mosaic);
                printf("\n");
            }

        } else {
            /* No new data yet — clear EOF, wait, retry */
            clearerr(f);
            mag_sleep_ms(POLL_MS);
        }
    }

    /* Final summary */
    printf("\n");
    printf("==========================================\n");
    printf("  BRAVO SESSION COMPLETE\n");
    printf("==========================================\n");
    printf("  Total frames     : %" PRIu64 "\n", total);
    if (total > 0) {
        printf("  Avg distance     : %.4f m\n", sum_dist / (double)total);
        printf("  Avg radial drift : %+.4f m/s\n", sum_rad / (double)total);
        printf("  Approach  : %" PRIu64 "\n", approach);
        printf("  Separation: %" PRIu64 "\n", separate);
        printf("  Angular   : %" PRIu64 "\n", angular);
        printf("  Stable    : %" PRIu64 "\n", stable);
    }
    printf("\n  Run: charlie  to verify in replay mode.\n\n");

    fclose(f);
    return 0;
}
