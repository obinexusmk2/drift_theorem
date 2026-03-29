/*
 * alpha/main.c — OBINexus MAG Alpha (Marco — Transmitter)
 *
 * Alpha is the TRANSMITTER — the "Marco" of the Marco/Polo radio dish pair.
 * It simulates a spring-physics drone carrying a 500g payload over 50m,
 * computes live drift metrics, and writes MagPackets to the shared log file.
 * Bravo tails that file in real time (no sockets needed — works on MinGW).
 *
 * Spring model:
 *   x(t) = A·sin(2πf·t)          — lateral roll
 *   y(t) = A·cos(2πf·t)          — pitch / forward
 *   z(t) = alt + A/2·sin(2πf·t)  — yaw / elevation
 *
 * IPC: file-based tail-follow via MAG_LOG_PATH
 * No POSIX sockets required — compiles on MinGW, MSYS2, Linux, WSL.
 *
 * Nnamdi M. Okpala — OBINexus Computing
 */

#include "../../include/lib/mag.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <math.h>

/* ─── Windows vs POSIX signal ────────────────────────── */
#ifdef _WIN32
  #include <windows.h>
  static BOOL WINAPI console_handler(DWORD type) {
      (void)type;
      return TRUE; /* handled — main loop checks g_running */
  }
#else
  #include <unistd.h>
#endif

/* ─── runtime config ─────────────────────────────────── */
#define ALPHA_HZ        10      /* frames per second           */
#define ALPHA_SLEEP_MS  100     /* milliseconds between frames */

static volatile int g_running = 1;

#ifndef _WIN32
static void handle_signal(int sig) { (void)sig; g_running = 0; }
#endif

/* ─── banner ─────────────────────────────────────────── */
static void print_banner(void) {
    mag_print_header();
    printf("  ALPHA  (Marco -- Transmitter)\n");
    printf("  IPC    : file-based tail-follow (no sockets)\n");
    printf("  Log    : %s\n", MAG_LOG_PATH);
    printf("  Rate   : %d Hz\n", ALPHA_HZ);
    printf("  Payload: %.0fg @ %.0fm altitude\n",
           MAG_DRONE_MASS_KG * 1000.0, MAG_DRONE_ALT_MAX);
    printf("\n");
    printf("  Start Bravo in another terminal to see live drift.\n");
    printf("  Press Ctrl-C to stop.\n\n");
}

/* ─── main ───────────────────────────────────────────── */
int main(void) {

#ifdef _WIN32
    SetConsoleCtrlHandler(console_handler, TRUE);
#else
    signal(SIGINT,  handle_signal);
    signal(SIGTERM, handle_signal);
#endif

    print_banner();

    /* Open (truncate) log file — fresh session */
    FILE *logf = fopen(MAG_LOG_PATH, "w");
    if (!logf) {
        fprintf(stderr, "[alpha] ERROR: cannot open log %s\n", MAG_LOG_PATH);
        return 1;
    }
    /* CSV header for Charlie / Bravo to parse */
    fprintf(logf,
        "# OBINexus MAG Alpha Log\n"
        "# seq,timestamp,cx,cy,cz,px,py,pz,rx,ry,rz,"
        "radial_drift,angular_drift,work,state,pole,trinary\n");
    fflush(logf);

    /* Spring-physics drone (Polo orbits Marco) */
    DroneModel drone = {
        .amplitude   = 5.0,
        .frequency   = 0.2,
        .phase_roll  = 0.0,
        .phase_pitch = 3.14159265 / 2.0,
        .phase_yaw   = 3.14159265 / 4.0,
        .altitude    = MAG_DRONE_ALT_MAX,
        .mass_kg     = MAG_DRONE_MASS_KG
    };

    /* Observer (camera / Marco) fixed at origin */
    Vec3D camera = {0.0, 0.0, 0.0};

    /* Mosaic memory */
    MosaicMemory mosaic;
    mag_mosaic_init(&mosaic);

    Vec3D    prev_rel  = {0.0, 0.0, drone.altitude};
    double   prev_dist = drone.altitude;
    uint32_t seq       = 0;
    double   t_start   = mag_timestamp();

    printf("[alpha] Transmitting...\n\n");

    /* ── main loop ─────────────────────────────── */
    while (g_running) {
        double t_now = mag_timestamp() - t_start;
        Vec3D  tgt   = mag_drone_position(&drone, t_now);

        double dt = (double)ALPHA_SLEEP_MS / 1000.0;
        MagPacket pkt = mag_build_packet(camera, tgt,
                                         prev_rel, prev_dist, dt, seq);

        /* Write packet to log (Bravo reads this) */
        mag_packet_log(logf, &pkt);

        /* Update mosaic */
        if (mag_mosaic_write(&mosaic, pkt.radial_drift))
            printf("[alpha] Mosaic flush -> Full Read #%d\n",
                   mosaic.full_reads);

        /* Console output every second */
        if (seq % ALPHA_HZ == 0) {
            printf("[alpha #%-5u] t=%6.2fs  |V|=%7.3fm  "
                   "D_r=%+7.4f  w=%+7.4f  %s\n",
                   seq, t_now,
                   pkt.distance,
                   pkt.radial_drift,
                   pkt.angular_drift,
                   DRIFT_STATE_NAMES[pkt.drift_state]);
        }

        prev_rel  = pkt.rel_vec;
        prev_dist = pkt.distance;
        seq++;

        mag_sleep_ms(ALPHA_SLEEP_MS);
    }

    printf("\n[alpha] Done. %u frames -> %s\n", seq, MAG_LOG_PATH);
    mag_mosaic_print(&mosaic);
    fclose(logf);
    return 0;
}
