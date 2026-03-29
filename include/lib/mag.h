/*
 * mag.h — OBINexus Magnetic Drift Library
 *
 * Implements the Drift Theorem for Self-Referential Vision Systems
 * as defined by Nnamdi M. Okpala — OBINexus Computing
 *
 * Framework:
 *   Drift Theorem:      D(t) = dV(t)/dt,  V(t) = P(t) - C(t)
 *   Radial Drift:       D_r  = d|V(t)|/dt
 *   Angular Drift:      ω    = dθ/dt
 *   Weighted Obs:       W(t) = (2/3)P(t) + (1/3)P(t-Δt)
 *   Magnetic Poles:     (++),(+-),(-+),(--) → 4 feedback loops
 *   Trinary Spin:       -1, 0, +1  (minus, zero, plus)
 *   Mosaic Memory:      4 writes + 2 reads = 1 full read
 *                       4 reads  + 2 writes = 1 full write
 *
 * Toolchain: riftlang.exe → .so.a → rift.exe → gosilang
 * Build:     nlink → polybuild
 */

#ifndef MAG_H
#define MAG_H

#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

/* ─────────────────────────────────────────────
 * CROSS-PLATFORM: Windows (MinGW) vs POSIX
 * ───────────────────────────────────────────── */
#ifdef _WIN32
  #include <windows.h>
  /* Sleep takes milliseconds on Windows */
  #define mag_sleep_ms(ms)  Sleep((DWORD)(ms))
  /* No CLOCK_MONOTONIC on MinGW — use GetTickCount64 */
  static inline double mag_timestamp_impl(void) {
      return (double)GetTickCount64() / 1000.0;
  }
#else
  #include <unistd.h>
  #include <time.h>
  #define mag_sleep_ms(ms)  usleep((unsigned int)((ms) * 1000))
  static inline double mag_timestamp_impl(void) {
      struct timespec ts;
      clock_gettime(CLOCK_MONOTONIC, &ts);
      return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
  }
#endif

/* ─────────────────────────────────────────────
 * VERSION
 * ───────────────────────────────────────────── */
#define MAG_VERSION_MAJOR 1
#define MAG_VERSION_MINOR 0
#define MAG_VERSION_PATCH 0
#define MAG_VERSION_STR   "1.0.0"

/* ─────────────────────────────────────────────
 * PHYSICAL CONSTANTS
 * ───────────────────────────────────────────── */
#define MAG_ALPHA_WEIGHT   (2.0 / 3.0)  /* weighted observation α */
#define MAG_BETA_WEIGHT    (1.0 / 3.0)  /* weighted observation (1-α) */
#define MAG_DRIFT_EPSILON  1e-6         /* stable-state threshold */
#define MAG_RADIAL_MAX     1000.0       /* max radial distance (metres) */
#define MAG_DRONE_MASS_KG  0.5          /* 500g payload mass */
#define MAG_DRONE_ALT_MAX  50.0         /* 50m altitude law limit */
#define MAG_SPRING_K       9.8          /* spring constant (N/m) */

/* Socket path for Alpha → Bravo IPC */
#define MAG_SOCKET_PATH    "/tmp/mag_marco_polo.sock"
/* Log file for Charlie replay */
#define MAG_LOG_PATH       "/tmp/mag_drift.log"

/* Mosaic color addresses — #BC #5F #A9 */
#define MAG_COLOR_BC  0xBC
#define MAG_COLOR_5F  0x5F
#define MAG_COLOR_A9  0xA9

/* Mosaic ratios */
#define MAG_MOSAIC_WRITES_PER_READ   4
#define MAG_MOSAIC_READS_PER_WRITE   4
#define MAG_MOSAIC_READ_DIVISOR      2
#define MAG_MOSAIC_WRITE_DIVISOR     2

/* ─────────────────────────────────────────────
 * CORE VECTOR TYPE
 * ───────────────────────────────────────────── */
typedef struct {
    double x;  /* roll   axis — lateral displacement */
    double y;  /* pitch  axis — forward/back */
    double z;  /* yaw    axis — elevation / force */
} Vec3D;

/* ─────────────────────────────────────────────
 * MAGNETIC POLE STATES — 4 feedback loops
 *
 *  (++) NORTH_NORTH → repel → separation
 *  (+-) NORTH_SOUTH → attract → approach
 *  (-+) SOUTH_NORTH → attract → approach (mirror)
 *  (--) SOUTH_SOUTH → repel → stable lock
 * ───────────────────────────────────────────── */
typedef enum {
    MAG_POLE_PP = 0,  /* (++) positive-positive — repulsion/separation */
    MAG_POLE_PM = 1,  /* (+-) positive-negative — attraction/approach   */
    MAG_POLE_MP = 2,  /* (-+) negative-positive — attraction (mirror)   */
    MAG_POLE_MM = 3   /* (--) negative-negative — stable lock            */
} MagPole;

extern const char *MAG_POLE_NAMES[4];

/* ─────────────────────────────────────────────
 * DRIFT STATE CLASSIFICATION
 * ───────────────────────────────────────────── */
typedef enum {
    DRIFT_STATE_APPROACH      = 0,  /* D_r < 0         — closing      */
    DRIFT_STATE_SEPARATION    = 1,  /* D_r > 0         — pulling away  */
    DRIFT_STATE_ANGULAR       = 2,  /* ω > ε           — lateral shift */
    DRIFT_STATE_STABLE        = 3   /* |D_r|≈0, ω≈0    — locked        */
} DriftStateClass;

extern const char *DRIFT_STATE_NAMES[4];

/* ANSI color codes for drift state visualization */
#define MAG_COLOR_APPROACH    "\033[32m"  /* green  */
#define MAG_COLOR_SEPARATION  "\033[31m"  /* red    */
#define MAG_COLOR_ANGULAR     "\033[33m"  /* yellow */
#define MAG_COLOR_STABLE      "\033[36m"  /* cyan   */
#define MAG_COLOR_RESET       "\033[0m"

/* ─────────────────────────────────────────────
 * TRINARY SPIN OPERATOR
 * Three states in one: yes / maybe / no
 *                      +1  /   0   / -1
 * GPS analogy: locked / half-locked / not-locked
 * ───────────────────────────────────────────── */
typedef enum {
    TRINARY_MINUS = -1,  /* no  / not-locked / south  */
    TRINARY_ZERO  =  0,  /* maybe / half-locked        */
    TRINARY_PLUS  = +1   /* yes / locked / north       */
} TrinaryState;

extern const char *TRINARY_NAMES[3];

static inline const char *trinary_name(TrinaryState t) {
    return TRINARY_NAMES[(int)t + 1];
}

/* ─────────────────────────────────────────────
 * MOSAIC MEMORY — colour-coded cybernetic store
 * Row = Read   Col = Write
 * 4 writes + 2 reads = 1 full read
 * 4 reads  + 2 writes = 1 full write
 * ───────────────────────────────────────────── */
typedef struct {
    uint8_t  color[3];      /* #BC #5F #A9 — address region  */
    int      write_count;   /* pending write ops              */
    int      read_count;    /* pending read ops               */
    double   value;         /* stored scalar payload          */
    int      full_reads;    /* completed full reads           */
    int      full_writes;   /* completed full writes          */
} MosaicMemory;

/* ─────────────────────────────────────────────
 * DRIFT OBSERVATION PACKET
 * Transmitted: Alpha → Bravo
 * Logged:      Alpha → mag_drift.log (Charlie reads)
 * ───────────────────────────────────────────── */
typedef struct {
    double        timestamp;      /* seconds since epoch          */
    Vec3D         cam_pos;        /* C(t) — camera/observer       */
    Vec3D         tgt_pos;        /* P(t) — target/drone          */
    Vec3D         rel_vec;        /* V(t) = P(t) - C(t)           */
    Vec3D         drift_vec;      /* D(t) = dV/dt                 */
    double        distance;       /* |V(t)|                       */
    double        radial_drift;   /* D_r = d|V|/dt                */
    double        angular_drift;  /* ω = dθ/dt                    */
    Vec3D         weighted_obs;   /* W(t) = α·P(t) + (1-α)·P(t-1)*/
    DriftStateClass drift_state;  /* APPROACH/SEPARATION/etc.     */
    MagPole       pole_state;     /* (++),(+-),(-+),(--)          */
    TrinaryState  trinary;        /* -1, 0, +1                    */
    double        work_joules;    /* W = F × d (elevation force)  */
    uint32_t      seq;            /* sequence number              */
} MagPacket;

/* ─────────────────────────────────────────────
 * SPRING PHYSICS DRONE MODEL
 * Sinusoidal trajectory: spring attached drone
 * roll/pitch/yaw represent orbital motion
 * ───────────────────────────────────────────── */
typedef struct {
    double amplitude;   /* metres — spatial extent   */
    double frequency;   /* Hz     — oscillation rate */
    double phase_roll;  /* radians                   */
    double phase_pitch; /* radians                   */
    double phase_yaw;   /* radians                   */
    double altitude;    /* base altitude in metres   */
    double mass_kg;     /* payload mass              */
} DroneModel;

/* ─────────────────────────────────────────────
 * FUNCTION DECLARATIONS
 * ───────────────────────────────────────────── */

/* --- Vector math --- */
Vec3D    mag_vec3_add(Vec3D a, Vec3D b);
Vec3D    mag_vec3_sub(Vec3D a, Vec3D b);
Vec3D    mag_vec3_scale(Vec3D v, double s);
double   mag_vec3_dot(Vec3D a, Vec3D b);
double   mag_vec3_mag(Vec3D v);
Vec3D    mag_vec3_normalize(Vec3D v);

/* --- Drift theorem core --- */
Vec3D    mag_relative_vector(Vec3D P, Vec3D C);
double   mag_distance(Vec3D V);
Vec3D    mag_drift_vector(Vec3D V_t, Vec3D V_prev, double dt);
double   mag_radial_drift(double d_t, double d_prev, double dt);
double   mag_angular_drift_angle(Vec3D V_t, Vec3D V_prev);
double   mag_angular_drift_rate(Vec3D V_t, Vec3D V_prev, double dt);
Vec3D    mag_weighted_observation(Vec3D P_t, Vec3D P_prev, double alpha);
double   mag_work(double force_n, double displacement_m);

/* --- Classification --- */
DriftStateClass mag_classify_drift(double radial, double angular);
MagPole         mag_classify_poles(double radial, double angular);
TrinaryState    mag_trinary_state(double value, double pos_thresh, double neg_thresh);

/* --- Mosaic Memory --- */
void     mag_mosaic_init(MosaicMemory *m);
int      mag_mosaic_write(MosaicMemory *m, double value);
int      mag_mosaic_read(MosaicMemory *m, double *out);
void     mag_mosaic_print(const MosaicMemory *m);

/* --- Spring drone simulation --- */
Vec3D    mag_drone_position(const DroneModel *d, double t);

/* --- Packet construction & display --- */
MagPacket mag_build_packet(Vec3D cam, Vec3D tgt, Vec3D prev_rel,
                            double prev_dist, double dt, uint32_t seq);
void      mag_print_packet(const MagPacket *p, int use_color);
void      mag_print_header(void);

/* --- Serialization for IPC/log --- */
int  mag_packet_serialize(const MagPacket *p, char *buf, size_t bufsz);
int  mag_packet_deserialize(const char *buf, MagPacket *p);
void mag_packet_log(FILE *f, const MagPacket *p);

/* --- Utility --- */
double   mag_timestamp(void);
void     mag_vec3_print(const char *label, Vec3D v);
const char *mag_pole_name(MagPole p);
const char *mag_drift_state_name(DriftStateClass s);
const char *mag_drift_color(DriftStateClass s);

#endif /* MAG_H */
