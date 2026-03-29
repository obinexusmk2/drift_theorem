/*
 * charlie/main.c — OBINexus MAG Charlie (Trinary Verifier — REPL)
 *
 * Charlie is the VERIFIER — the trinary drift verification engine with
 * a live REPL for manual computation and a replay engine for log review.
 *
 * Modes:
 *   [1] REPL   — interactive manual drift calculations
 *   [2] REPLAY — replay Alpha's log file with frame-by-frame verification
 *   [3] CALC   — one-shot standard drift computation from CLI args
 *
 * REPL Commands:
 *   calc  <px> <py> <pz> <cx> <cy> <cz>   — compute full drift packet
 *   radial <d_t> <d_prev> <dt>             — compute D_r
 *   angular <vx1> <vy1> <vz1> <vx2> <vy2> <vz2> <dt>  — compute ω
 *   weighted <px> <py> <pz> <qx> <qy> <qz>             — W(t) = 2/3·P + 1/3·Q
 *   work <force> <displacement>            — W = F × d
 *   trinary <value> <pos_thresh> <neg_thresh>           — trinary state
 *   mosaic write <value>                   — write to mosaic memory
 *   mosaic read                            — read from mosaic memory
 *   mosaic show                            — print mosaic state
 *   poles <radial> <angular>               — classify magnetic poles
 *   replay [file]                          — replay log file
 *   help                                   — list commands
 *   quit / exit                            — exit REPL
 *
 * Nnamdi M. Okpala — OBINexus Computing
 */

#include "../../include/lib/mag.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include <ctype.h>
#include <inttypes.h>

#define CHARLIE_VERSION  "1.0.0"
#define REPL_BUF_SZ      512
#define REPL_MAX_ARGS    16

/* ─── global mosaic state for REPL session ─── */
static MosaicMemory g_mosaic;

/* ─── helper: trim leading/trailing whitespace ── */
static char *strtrim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)*(e - 1))) e--;
    *e = '\0';
    return s;
}

/* ─── split into tokens ──────────────────────── */
static int tokenize(char *line, char **argv, int max) {
    int argc = 0;
    char *p = line;
    while (*p && argc < max) {
        while (isspace((unsigned char)*p)) p++;
        if (!*p) break;
        argv[argc++] = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        if (*p) *p++ = '\0';
    }
    return argc;
}

/* ─── print charlie banner ───────────────────── */
static void print_banner(void) {
    mag_print_header();
    printf("  CHARLIE  (Trinary Verifier — REPL v%s)\n", CHARLIE_VERSION);
    printf("  Role   : Input/Output computation & replay engine\n");
    printf("  Log    : %s\n\n", MAG_LOG_PATH);
    printf("  Type 'help' for commands, 'replay' to verify Alpha's log.\n\n");
}

/* ─── print help ─────────────────────────────── */
static void print_help(void) {
    printf("\n");
    printf("  OBINexus MAG Charlie — Command Reference\n");
    printf("  ─────────────────────────────────────────────────────────\n");
    printf("  DRIFT CALCULATIONS:\n");
    printf("    calc  <px> <py> <pz> <cx> <cy> <cz>\n");
    printf("          Full drift packet: V(t), D_r, ω, W(t), poles, trinary\n\n");
    printf("    radial <d_t> <d_prev> <dt>\n");
    printf("          Radial drift: D_r = (d_t - d_prev) / dt\n\n");
    printf("    angular <vx1 vy1 vz1> <vx2 vy2 vz2> <dt>\n");
    printf("          Angular drift rate: ω = θ / dt\n\n");
    printf("    weighted <px py pz> <qx qy qz>\n");
    printf("          Weighted obs: W(t) = (2/3)P + (1/3)Q\n\n");
    printf("    work <force_N> <displacement_m>\n");
    printf("          Work: W = F × d  (elevation force × distance)\n\n");
    printf("  CLASSIFICATION:\n");
    printf("    trinary <value> <pos_thresh> <neg_thresh>\n");
    printf("          Trinary spin state: -1, 0, +1\n\n");
    printf("    poles <radial> <angular>\n");
    printf("          Magnetic pole pair: (++), (+-), (-+), (--)\n\n");
    printf("  MOSAIC MEMORY:\n");
    printf("    mosaic write <value>   Write to mosaic (4W+2R=1 full read)\n");
    printf("    mosaic read            Read from mosaic (4R+2W=1 full write)\n");
    printf("    mosaic show            Display mosaic state\n\n");
    printf("  SESSION:\n");
    printf("    replay [file]          Replay Alpha log and verify all frames\n");
    printf("    help                   Show this help\n");
    printf("    quit / exit            Exit Charlie\n");
    printf("  ─────────────────────────────────────────────────────────\n\n");
}

/* ─── cmd: calc ──────────────────────────────── */
static void cmd_calc(int argc, char **argv) {
    if (argc < 7) {
        printf("  usage: calc <px> <py> <pz> <cx> <cy> <cz>\n");
        return;
    }
    Vec3D P = { atof(argv[1]), atof(argv[2]), atof(argv[3]) };
    Vec3D C = { atof(argv[4]), atof(argv[5]), atof(argv[6]) };

    Vec3D V   = mag_relative_vector(P, C);
    double d  = mag_distance(V);

    /* Use zero-vector as prev for first manual calc */
    Vec3D  V_prev = {0.0, 0.0, 0.0};
    double d_prev = 0.0;
    double dt     = 0.1;

    Vec3D  D   = mag_drift_vector(V, V_prev, dt);
    double Dr  = mag_radial_drift(d, d_prev, dt);
    double omega = mag_angular_drift_rate(V, V_prev, dt);
    Vec3D  W   = mag_weighted_observation(P, C, MAG_ALPHA_WEIGHT);
    double work = mag_work(P.z * MAG_DRONE_MASS_KG * 9.81, d);

    DriftStateClass state = mag_classify_drift(Dr, omega);
    MagPole         pole  = mag_classify_poles(Dr, omega);
    TrinaryState    tri   = mag_trinary_state(Dr, 0.1, 0.1);

    printf("\n");
    printf("  ── Drift Calculation Results ──────────────────────────\n");
    mag_vec3_print("  Target P(t):", P);
    mag_vec3_print("  Camera C(t):", C);
    mag_vec3_print("  V(t)=P-C:", V);
    mag_vec3_print("  D(t)=dV/dt:", D);
    mag_vec3_print("  W(t)=(2/3)P+(1/3)C:", W);
    printf("  |V(t)|    = %.6f m\n",   d);
    printf("  D_r       = %+.6f m/s\n", Dr);
    printf("  ω         = %+.6f rad/s\n", omega);
    printf("  Work      = %.6f J\n",   work);
    printf("  State     = %s\n",       mag_drift_state_name(state));
    printf("  Poles     = %s\n",       mag_pole_name(pole));
    printf("  Trinary   = %s\n",       trinary_name(tri));
    printf("  ────────────────────────────────────────────────────────\n\n");
}

/* ─── cmd: radial ────────────────────────────── */
static void cmd_radial(int argc, char **argv) {
    if (argc < 4) {
        printf("  usage: radial <d_t> <d_prev> <dt>\n"); return;
    }
    double d_t    = atof(argv[1]);
    double d_prev = atof(argv[2]);
    double dt     = atof(argv[3]);
    double Dr     = mag_radial_drift(d_t, d_prev, dt);
    printf("\n  D_r = (%.4f - %.4f) / %.4f = %+.6f m/s\n",
           d_t, d_prev, dt, Dr);
    printf("  State: %s\n\n",
           Dr < 0 ? "APPROACH (closing)" :
           Dr > 0 ? "SEPARATION (pulling away)" : "STABLE");
}

/* ─── cmd: angular ───────────────────────────── */
static void cmd_angular(int argc, char **argv) {
    if (argc < 8) {
        printf("  usage: angular <vx1 vy1 vz1> <vx2 vy2 vz2> <dt>\n"); return;
    }
    Vec3D V1 = { atof(argv[1]), atof(argv[2]), atof(argv[3]) };
    Vec3D V2 = { atof(argv[4]), atof(argv[5]), atof(argv[6]) };
    double dt = atof(argv[7]);

    double theta = mag_angular_drift_angle(V1, V2);
    double omega = mag_angular_drift_rate(V1, V2, dt);
    printf("\n  θ = arccos(V1·V2 / |V1||V2|) = %.6f rad (%.4f°)\n",
           theta, theta * 180.0 / M_PI);
    printf("  ω = θ / dt = %.6f / %.4f = %+.6f rad/s\n\n",
           theta, dt, omega);
}

/* ─── cmd: weighted ──────────────────────────── */
static void cmd_weighted(int argc, char **argv) {
    if (argc < 7) {
        printf("  usage: weighted <px py pz> <qx qy qz>\n"); return;
    }
    Vec3D P = { atof(argv[1]), atof(argv[2]), atof(argv[3]) };
    Vec3D Q = { atof(argv[4]), atof(argv[5]), atof(argv[6]) };
    Vec3D W = mag_weighted_observation(P, Q, MAG_ALPHA_WEIGHT);
    printf("\n  W(t) = (2/3)·[%.4f, %.4f, %.4f] + (1/3)·[%.4f, %.4f, %.4f]\n",
           P.x, P.y, P.z, Q.x, Q.y, Q.z);
    mag_vec3_print("  W(t):", W);
    printf("\n");
}

/* ─── cmd: work ──────────────────────────────── */
static void cmd_work(int argc, char **argv) {
    if (argc < 3) {
        printf("  usage: work <force_N> <displacement_m>\n"); return;
    }
    double F = atof(argv[1]);
    double d = atof(argv[2]);
    double W = mag_work(F, d);
    printf("\n  W = F × d = %.4f N × %.4f m = %.6f J\n\n", F, d, W);
}

/* ─── cmd: trinary ───────────────────────────── */
static void cmd_trinary(int argc, char **argv) {
    if (argc < 4) {
        printf("  usage: trinary <value> <pos_thresh> <neg_thresh>\n"); return;
    }
    double val    = atof(argv[1]);
    double pt     = atof(argv[2]);
    double nt     = atof(argv[3]);
    TrinaryState t = mag_trinary_state(val, pt, nt);
    printf("\n  value=%.4f  +thresh=%.4f  -thresh=%.4f\n", val, pt, nt);
    printf("  Trinary State: %s\n\n", trinary_name(t));
}

/* ─── cmd: poles ─────────────────────────────── */
static void cmd_poles(int argc, char **argv) {
    if (argc < 3) {
        printf("  usage: poles <radial> <angular>\n"); return;
    }
    double r = atof(argv[1]);
    double w = atof(argv[2]);
    MagPole p = mag_classify_poles(r, w);
    printf("\n  D_r=%.4f  ω=%.4f\n", r, w);
    printf("  Magnetic Poles: %s\n\n", mag_pole_name(p));
}

/* ─── cmd: mosaic ────────────────────────────── */
static void cmd_mosaic(int argc, char **argv) {
    if (argc < 2) {
        printf("  usage: mosaic [write <val> | read | show]\n"); return;
    }
    if (strcmp(argv[1], "write") == 0 && argc >= 3) {
        double v = atof(argv[2]);
        int flushed = mag_mosaic_write(&g_mosaic, v);
        printf("\n  Mosaic WRITE %.4f", v);
        if (flushed)
            printf("  → FLUSH → Full Read #%d\n", g_mosaic.full_reads);
        else
            printf("  (W=%d R=%d — need %d W + %d R for full read)\n",
                   g_mosaic.write_count, g_mosaic.read_count,
                   MAG_MOSAIC_WRITES_PER_READ, MAG_MOSAIC_READ_DIVISOR);
        printf("\n");
    } else if (strcmp(argv[1], "read") == 0) {
        double out;
        int flushed = mag_mosaic_read(&g_mosaic, &out);
        printf("\n  Mosaic READ → %.4f", out);
        if (flushed)
            printf("  → FLUSH → Full Write #%d\n", g_mosaic.full_writes);
        else
            printf("  (R=%d W=%d — need %d R + %d W for full write)\n",
                   g_mosaic.read_count, g_mosaic.write_count,
                   MAG_MOSAIC_READS_PER_WRITE, MAG_MOSAIC_WRITE_DIVISOR);
        printf("\n");
    } else if (strcmp(argv[1], "show") == 0) {
        printf("\n");
        mag_mosaic_print(&g_mosaic);
        printf("\n");
    } else {
        printf("  usage: mosaic [write <val> | read | show]\n");
    }
}

/* ─── cmd: replay ─────────────────────────────── */
static void cmd_replay(int argc, char **argv) {
    const char *path = (argc >= 2) ? argv[1] : MAG_LOG_PATH;

    FILE *f = fopen(path, "r");
    if (!f) {
        printf("  [charlie] Cannot open log '%s': %s\n", path, strerror(errno));
        return;
    }

    printf("\n");
    printf("  ── REPLAY: %s ───────────────────────────────\n", path);
    printf("  Press Enter to step, 'a' for auto-play, 'q' to stop.\n\n");

    char line[512];
    uint64_t frame_count = 0;
    uint64_t error_count = 0;
    double   sum_dist    = 0.0;
    int      auto_play   = 0;

    /* State for verification */
    double   prev_dist = 0.0;
    int      first     = 1;

    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n') continue;

        MagPacket pkt;
        if (!mag_packet_deserialize(line, &pkt)) {
            error_count++;
            continue;
        }

        frame_count++;
        sum_dist += pkt.distance;

        /* Independent verification of this frame's drift values */
        Vec3D  v_check = mag_relative_vector(pkt.tgt_pos, pkt.cam_pos);
        double d_check = mag_distance(v_check);

        /* Verify D_r only after first frame (need prev_dist) */
        double Dr_verify = 0.0;
        double Dr_error  = 0.0;
        if (!first) {
            Dr_verify = mag_radial_drift(d_check, prev_dist, 0.1);
            Dr_error  = fabs(Dr_verify - pkt.radial_drift);
        }

        /* Verify drift state classification */
        DriftStateClass state_check = mag_classify_drift(pkt.radial_drift, pkt.angular_drift);
        MagPole         pole_check  = mag_classify_poles(pkt.radial_drift, pkt.angular_drift);
        TrinaryState    tri_check   = mag_trinary_state(pkt.radial_drift, 0.1, 0.1);

        int state_ok = (state_check == pkt.drift_state);
        int pole_ok  = (pole_check  == pkt.pole_state);
        int tri_ok   = (tri_check   == pkt.trinary);
        int dist_ok  = (fabs(d_check - pkt.distance) < 1e-3);

        const char *ok   = "\033[32m✓\033[0m";
        const char *fail = "\033[31m✗\033[0m";

        printf("  [FRAME #%-5u] t=%.3fs  |V|=%.4fm  D_r=%+.4f  ω=%+.4f\n",
               pkt.seq, pkt.timestamp,
               pkt.distance, pkt.radial_drift, pkt.angular_drift);
        printf("  Verify: dist%s  state%s  poles%s  trinary%s",
               dist_ok  ? ok : fail,
               state_ok ? ok : fail,
               pole_ok  ? ok : fail,
               tri_ok   ? ok : fail);
        if (!first && Dr_error > 1e-3)
            printf("  Dr_err=%.4f %s", Dr_error, fail);
        printf("\n");
        printf("  State: %s%s\033[0m  Poles: %s  Trinary: %s\n\n",
               mag_drift_color(pkt.drift_state),
               DRIFT_STATE_NAMES[pkt.drift_state],
               mag_pole_name(pkt.pole_state),
               trinary_name(pkt.trinary));

        prev_dist = pkt.distance;
        first = 0;

        if (!auto_play) {
            printf("  [↵ step | a=auto | q=quit] > ");
            fflush(stdout);
            char inp[8];
            if (fgets(inp, sizeof(inp), stdin)) {
                if (inp[0] == 'q') break;
                if (inp[0] == 'a') auto_play = 1;
            }
        }
    }

    fclose(f);

    printf("\n  ── Replay Summary ──────────────────────────────────────\n");
    printf("  Frames replayed : %" PRIu64 "\n", frame_count);
    printf("  Parse errors    : %" PRIu64 "\n", error_count);
    if (frame_count > 0)
        printf("  Avg |V(t)|      : %.4f m\n",
               sum_dist / (double)frame_count);
    printf("  ────────────────────────────────────────────────────────\n\n");
}

/* ─── REPL ───────────────────────────────────── */
static void run_repl(void) {
    char line[REPL_BUF_SZ];
    char *argv[REPL_MAX_ARGS];

    while (1) {
        printf("charlie> ");
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin)) break;

        char *trimmed = strtrim(line);
        if (!*trimmed) continue;

        int argc = tokenize(trimmed, argv, REPL_MAX_ARGS);
        if (argc == 0) continue;

        const char *cmd = argv[0];

        if (strcmp(cmd, "quit") == 0 || strcmp(cmd, "exit") == 0) {
            printf("  [charlie] Goodbye.\n\n");
            break;
        } else if (strcmp(cmd, "help") == 0) {
            print_help();
        } else if (strcmp(cmd, "calc") == 0) {
            cmd_calc(argc, argv);
        } else if (strcmp(cmd, "radial") == 0) {
            cmd_radial(argc, argv);
        } else if (strcmp(cmd, "angular") == 0) {
            cmd_angular(argc, argv);
        } else if (strcmp(cmd, "weighted") == 0) {
            cmd_weighted(argc, argv);
        } else if (strcmp(cmd, "work") == 0) {
            cmd_work(argc, argv);
        } else if (strcmp(cmd, "trinary") == 0) {
            cmd_trinary(argc, argv);
        } else if (strcmp(cmd, "poles") == 0) {
            cmd_poles(argc, argv);
        } else if (strcmp(cmd, "mosaic") == 0) {
            cmd_mosaic(argc, argv);
        } else if (strcmp(cmd, "replay") == 0) {
            cmd_replay(argc, argv);
        } else {
            printf("  Unknown command: '%s'  (type 'help')\n\n", cmd);
        }
    }
}

/* ─── main ───────────────────────────────────── */
int main(int argc, char *argv[]) {
    mag_mosaic_init(&g_mosaic);
    print_banner();

    /* CLI one-shot mode */
    if (argc >= 2) {
        if (strcmp(argv[1], "replay") == 0) {
            /* charlie replay [file] */
            char *rargs[3] = { "replay", argc >= 3 ? argv[2] : NULL, NULL };
            cmd_replay(argc >= 3 ? 2 : 1, rargs);
            return 0;
        }
        if (strcmp(argv[1], "calc") == 0 && argc >= 8) {
            /* charlie calc px py pz cx cy cz */
            cmd_calc(argc - 1, argv + 1);
            return 0;
        }
    }

    /* Interactive REPL */
    run_repl();
    return 0;
}
