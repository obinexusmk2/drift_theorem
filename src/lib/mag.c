/*
 * mag.c — OBINexus Magnetic Drift Library Implementation
 *
 * Implements: Drift Theorem, Mosaic Memory, Trinary Spin,
 *             Spring-Physics Drone Model, Magnetic Pole Classification
 *
 * Nnamdi M. Okpala — OBINexus Computing
 */

#include "../../include/lib/mag.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

/* ═══════════════════════════════════════════════════
 * GLOBAL STRING TABLES (declared extern in mag.h)
 * ═══════════════════════════════════════════════════ */

const char *MAG_POLE_NAMES[4] = {
    "(++) NORTH-NORTH — Repulsion/Separation",
    "(+-) NORTH-SOUTH — Attraction/Approach",
    "(-+) SOUTH-NORTH — Approach (Mirror)",
    "(--) SOUTH-SOUTH — Stable Lock"
};

const char *DRIFT_STATE_NAMES[4] = {
    "APPROACH   [D_r < 0]",
    "SEPARATION [D_r > 0]",
    "ANGULAR    [ω  > 0 ]",
    "STABLE     [locked ]"
};

const char *TRINARY_NAMES[3] = {
    "MINUS [-1] — Not Locked / South",
    "ZERO  [ 0] — Half Locked / Drift",
    "PLUS  [+1] — Locked / North"
};

/* ═══════════════════════════════════════════════════
 * VECTOR MATHEMATICS
 * ═══════════════════════════════════════════════════ */

Vec3D mag_vec3_add(Vec3D a, Vec3D b) {
    return (Vec3D){ a.x + b.x, a.y + b.y, a.z + b.z };
}

Vec3D mag_vec3_sub(Vec3D a, Vec3D b) {
    return (Vec3D){ a.x - b.x, a.y - b.y, a.z - b.z };
}

Vec3D mag_vec3_scale(Vec3D v, double s) {
    return (Vec3D){ v.x * s, v.y * s, v.z * s };
}

double mag_vec3_dot(Vec3D a, Vec3D b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

double mag_vec3_mag(Vec3D v) {
    return sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

Vec3D mag_vec3_normalize(Vec3D v) {
    double m = mag_vec3_mag(v);
    if (m < MAG_DRIFT_EPSILON)
        return (Vec3D){0.0, 0.0, 0.0};
    return mag_vec3_scale(v, 1.0 / m);
}

/* ═══════════════════════════════════════════════════
 * DRIFT THEOREM CORE
 * ═══════════════════════════════════════════════════ */

/*
 * V(t) = P(t) - C(t)
 * Relative observation vector: target minus observer
 */
Vec3D mag_relative_vector(Vec3D P, Vec3D C) {
    return mag_vec3_sub(P, C);
}

/*
 * d(t) = ||V(t)||
 * Observer-object distance (scalar)
 */
double mag_distance(Vec3D V) {
    return mag_vec3_mag(V);
}

/*
 * D(t) = dV/dt ≈ (V(t) - V(t-Δt)) / Δt
 * Drift vector — rate of change of relative observation
 */
Vec3D mag_drift_vector(Vec3D V_t, Vec3D V_prev, double dt) {
    if (dt < MAG_DRIFT_EPSILON) dt = MAG_DRIFT_EPSILON;
    Vec3D delta = mag_vec3_sub(V_t, V_prev);
    return mag_vec3_scale(delta, 1.0 / dt);
}

/*
 * D_r = dd(t)/dt ≈ (d(t) - d(t-Δt)) / Δt
 * Radial drift — approach (<0) or separation (>0)
 */
double mag_radial_drift(double d_t, double d_prev, double dt) {
    if (dt < MAG_DRIFT_EPSILON) dt = MAG_DRIFT_EPSILON;
    return (d_t - d_prev) / dt;
}

/*
 * θ = arccos( V(t)·V(t-Δt) / (|V(t)| · |V(t-Δt)|) )
 * Angle between successive observation vectors
 */
double mag_angular_drift_angle(Vec3D V_t, Vec3D V_prev) {
    double mag_t    = mag_vec3_mag(V_t);
    double mag_prev = mag_vec3_mag(V_prev);
    if (mag_t < MAG_DRIFT_EPSILON || mag_prev < MAG_DRIFT_EPSILON)
        return 0.0;
    double cosine = mag_vec3_dot(V_t, V_prev) / (mag_t * mag_prev);
    /* clamp to valid arccos domain [-1, 1] */
    if (cosine >  1.0) cosine =  1.0;
    if (cosine < -1.0) cosine = -1.0;
    return acos(cosine);
}

/*
 * ω = dθ/dt ≈ θ / Δt
 * Angular drift rate — lateral rotational change
 */
double mag_angular_drift_rate(Vec3D V_t, Vec3D V_prev, double dt) {
    if (dt < MAG_DRIFT_EPSILON) dt = MAG_DRIFT_EPSILON;
    double theta = mag_angular_drift_angle(V_t, V_prev);
    return theta / dt;
}

/*
 * W(t) = α·P(t) + (1-α)·P(t-Δt)
 * Weighted observation estimate — reduces frame-to-frame noise
 * Default: α = 2/3 (as specified in Drift Theorem)
 */
Vec3D mag_weighted_observation(Vec3D P_t, Vec3D P_prev, double alpha) {
    Vec3D a = mag_vec3_scale(P_t,   alpha);
    Vec3D b = mag_vec3_scale(P_prev, 1.0 - alpha);
    return mag_vec3_add(a, b);
}

/*
 * W = F × d
 * Work done (elevation/yaw axis = force in system)
 * Yaw component encodes elevation force: work = force × displacement
 */
double mag_work(double force_n, double displacement_m) {
    return force_n * displacement_m;
}

/* ═══════════════════════════════════════════════════
 * CLASSIFICATION FUNCTIONS
 * ═══════════════════════════════════════════════════ */

/*
 * Drift State Classification Table:
 *   APPROACH   : D_r < -ε
 *   SEPARATION : D_r > +ε
 *   ANGULAR    : |D_r| ≤ ε AND ω > ε
 *   STABLE     : |D_r| ≤ ε AND ω ≤ ε
 */
DriftStateClass mag_classify_drift(double radial, double angular) {
    if (radial < -MAG_DRIFT_EPSILON)
        return DRIFT_STATE_APPROACH;
    if (radial > MAG_DRIFT_EPSILON)
        return DRIFT_STATE_SEPARATION;
    if (fabs(angular) > MAG_DRIFT_EPSILON)
        return DRIFT_STATE_ANGULAR;
    return DRIFT_STATE_STABLE;
}

/*
 * Magnetic Pole Classification:
 * Maps drift geometry onto the 4-field feedback loop system.
 *
 *  (++) D_r > 0 AND ω > 0  → NORTH-NORTH — repulsion — separation
 *  (+-) D_r < 0 AND ω > 0  → NORTH-SOUTH — attraction — approach
 *  (-+) D_r < 0 AND ω ≤ 0  → SOUTH-NORTH — approach (axial mirror)
 *  (--) D_r ≈ 0 AND ω ≈ 0  → SOUTH-SOUTH — stable lock
 */
MagPole mag_classify_poles(double radial, double angular) {
    int r_pos = (radial  >  MAG_DRIFT_EPSILON);
    int r_neg = (radial  < -MAG_DRIFT_EPSILON);
    int w_pos = (angular >  MAG_DRIFT_EPSILON);

    if (r_pos && w_pos)  return MAG_POLE_PP;   /* (++) repel        */
    if (r_neg && w_pos)  return MAG_POLE_PM;   /* (+-) attract      */
    if (r_neg && !w_pos) return MAG_POLE_MP;   /* (-+) mirror pull  */
    return MAG_POLE_MM;                         /* (--) stable lock  */
}

/*
 * Trinary Spin Operator: three states in one
 *   value >  pos_thresh → TRINARY_PLUS  (+1) — locked / north
 *   value < -neg_thresh → TRINARY_MINUS (-1) — not locked / south
 *   otherwise           → TRINARY_ZERO  ( 0) — half locked / drift
 *
 * GPS analogy: half-locked = drifting but tracking
 */
TrinaryState mag_trinary_state(double value, double pos_thresh, double neg_thresh) {
    if (value >  pos_thresh) return TRINARY_PLUS;
    if (value < -neg_thresh) return TRINARY_MINUS;
    return TRINARY_ZERO;
}

/* ═══════════════════════════════════════════════════
 * MOSAIC MEMORY
 * Colour-coded cybernetic feedback store
 * Row = Read | Col = Write
 *
 * Ratio law:
 *   4 writes + 2 reads → flush → 1 full read operation
 *   4 reads  + 2 writes → flush → 1 full write operation
 * ═══════════════════════════════════════════════════ */

void mag_mosaic_init(MosaicMemory *m) {
    m->color[0]   = MAG_COLOR_BC;
    m->color[1]   = MAG_COLOR_5F;
    m->color[2]   = MAG_COLOR_A9;
    m->write_count = 0;
    m->read_count  = 0;
    m->value       = 0.0;
    m->full_reads  = 0;
    m->full_writes = 0;
}

/*
 * Write a value into mosaic memory.
 * Returns 1 if a full read flush occurred (4W+2R→1FR).
 */
int mag_mosaic_write(MosaicMemory *m, double value) {
    m->value = value;
    m->write_count++;
    int flushed = 0;
    /* 4 writes + 2 reads = 1 full read */
    if (m->write_count >= MAG_MOSAIC_WRITES_PER_READ &&
        m->read_count  >= MAG_MOSAIC_READ_DIVISOR) {
        m->full_reads++;
        m->write_count = 0;
        m->read_count  = 0;
        flushed = 1;
    }
    return flushed;
}

/*
 * Read from mosaic memory.
 * Returns 1 if a full write flush occurred (4R+2W→1FW).
 */
int mag_mosaic_read(MosaicMemory *m, double *out) {
    *out = m->value;
    m->read_count++;
    int flushed = 0;
    /* 4 reads + 2 writes = 1 full write */
    if (m->read_count  >= MAG_MOSAIC_READS_PER_WRITE &&
        m->write_count >= MAG_MOSAIC_WRITE_DIVISOR) {
        m->full_writes++;
        m->write_count = 0;
        m->read_count  = 0;
        flushed = 1;
    }
    return flushed;
}

void mag_mosaic_print(const MosaicMemory *m) {
    printf("  Mosaic [#%02X #%02X #%02X] W=%d R=%d val=%.4f FR=%d FW=%d\n",
           m->color[0], m->color[1], m->color[2],
           m->write_count, m->read_count,
           m->value,
           m->full_reads, m->full_writes);
}

/* ═══════════════════════════════════════════════════
 * SPRING PHYSICS DRONE MODEL
 * Marco / Polo radio-dish simulation
 *
 * Drone follows spring-attached sinusoidal trajectory:
 *   x(t) = A·sin(2πf·t + φ_roll)   — lateral drift
 *   y(t) = A·cos(2πf·t + φ_pitch)  — forward/back
 *   z(t) = alt + A/2·sin(2πf·t + φ_yaw) — elevation
 *
 * The observer (camera/Marco) remains at origin.
 * ═══════════════════════════════════════════════════ */

Vec3D mag_drone_position(const DroneModel *d, double t) {
    double omega = 2.0 * M_PI * d->frequency;
    Vec3D pos;
    pos.x = d->amplitude * sin(omega * t + d->phase_roll);
    pos.y = d->amplitude * cos(omega * t + d->phase_pitch);
    pos.z = d->altitude  + (d->amplitude * 0.5) * sin(omega * t + d->phase_yaw);
    return pos;
}

/* ═══════════════════════════════════════════════════
 * PACKET CONSTRUCTION
 * ═══════════════════════════════════════════════════ */

MagPacket mag_build_packet(Vec3D cam, Vec3D tgt, Vec3D prev_rel,
                            double prev_dist, double dt, uint32_t seq) {
    MagPacket p;
    memset(&p, 0, sizeof(p));

    p.seq       = seq;
    p.timestamp = mag_timestamp();
    p.cam_pos   = cam;
    p.tgt_pos   = tgt;

    /* V(t) = P(t) - C(t) */
    p.rel_vec  = mag_relative_vector(tgt, cam);
    p.distance = mag_distance(p.rel_vec);

    /* D(t) = dV/dt */
    p.drift_vec = mag_drift_vector(p.rel_vec, prev_rel, dt);

    /* D_r = dd/dt */
    p.radial_drift = mag_radial_drift(p.distance, prev_dist, dt);

    /* ω = dθ/dt */
    p.angular_drift = mag_angular_drift_rate(p.rel_vec, prev_rel, dt);

    /* W(t) = (2/3)P(t) + (1/3)P(t-1) */
    p.weighted_obs = mag_weighted_observation(tgt, cam, MAG_ALPHA_WEIGHT);

    /* W = F × d  — elevation × mass × g */
    double force_n = p.tgt_pos.z * MAG_DRONE_MASS_KG * 9.81;
    p.work_joules  = mag_work(force_n, p.distance);

    /* Classification */
    p.drift_state = mag_classify_drift(p.radial_drift, p.angular_drift);
    p.pole_state  = mag_classify_poles(p.radial_drift, p.angular_drift);
    p.trinary     = mag_trinary_state(p.radial_drift, 0.1, 0.1);

    return p;
}

/* ═══════════════════════════════════════════════════
 * DISPLAY
 * ═══════════════════════════════════════════════════ */

void mag_print_header(void) {
    printf("\n");
    printf("╔══════════════════════════════════════════════════════════╗\n");
    printf("║         OBINexus MAG — Drift Theorem Engine v%-10s║\n", MAG_VERSION_STR);
    printf("║         Nnamdi M. Okpala — OBINexus Computing            ║\n");
    printf("╚══════════════════════════════════════════════════════════╝\n");
    printf("\n");
}

void mag_vec3_print(const char *label, Vec3D v) {
    printf("  %-18s [x=%+8.4f  y=%+8.4f  z=%+8.4f]\n",
           label, v.x, v.y, v.z);
}

void mag_print_packet(const MagPacket *p, int use_color) {
    const char *col = use_color ? mag_drift_color(p->drift_state) : "";
    const char *rst = use_color ? MAG_COLOR_RESET : "";

    printf("┌─ SEQ #%-6u  T=%.4fs ─────────────────────────────────────┐\n",
           p->seq, p->timestamp);
    mag_vec3_print("Camera C(t):", p->cam_pos);
    mag_vec3_print("Target P(t):", p->tgt_pos);
    mag_vec3_print("Rel Vec V(t):", p->rel_vec);
    mag_vec3_print("Drift D(t):", p->drift_vec);
    mag_vec3_print("Weighted W(t):", p->weighted_obs);
    printf("  %-18s  %.6f m\n",  "Distance |V(t)|:", p->distance);
    printf("  %-18s %+.6f m/s\n","Radial D_r:",      p->radial_drift);
    printf("  %-18s %+.6f r/s\n","Angular ω:",        p->angular_drift);
    printf("  %-18s  %.6f J\n",  "Work W=F×d:",       p->work_joules);
    printf("  %-18s  %s%s%s\n",  "Drift State:",
           col, DRIFT_STATE_NAMES[p->drift_state], rst);
    printf("  %-18s  %s\n",      "Mag Poles:",  MAG_POLE_NAMES[p->pole_state]);
    printf("  %-18s  %s\n",      "Trinary:",    trinary_name(p->trinary));
    printf("└──────────────────────────────────────────────────────────┘\n");
}

/* ═══════════════════════════════════════════════════
 * SERIALIZATION — newline-delimited CSV for IPC/log
 * Format: seq,timestamp,cx,cy,cz,px,py,pz,dr,aw,work,state,pole,trinary
 * ═══════════════════════════════════════════════════ */

int mag_packet_serialize(const MagPacket *p, char *buf, size_t bufsz) {
    return snprintf(buf, bufsz,
        "%u,%.6f,"
        "%.6f,%.6f,%.6f,"   /* cam xyz */
        "%.6f,%.6f,%.6f,"   /* tgt xyz */
        "%.6f,%.6f,%.6f,"   /* rel xyz */
        "%.6f,%.6f,%.6f,"   /* d_r, omega, work */
        "%d,%d,%d\n",       /* state, pole, trinary */
        p->seq, p->timestamp,
        p->cam_pos.x, p->cam_pos.y, p->cam_pos.z,
        p->tgt_pos.x, p->tgt_pos.y, p->tgt_pos.z,
        p->rel_vec.x,  p->rel_vec.y,  p->rel_vec.z,
        p->radial_drift, p->angular_drift, p->work_joules,
        (int)p->drift_state, (int)p->pole_state, (int)p->trinary
    );
}

int mag_packet_deserialize(const char *buf, MagPacket *p) {
    int state, pole, trinary;
    int n = sscanf(buf,
        "%u,%lf,"
        "%lf,%lf,%lf,"
        "%lf,%lf,%lf,"
        "%lf,%lf,%lf,"
        "%lf,%lf,%lf,"
        "%d,%d,%d",
        &p->seq, &p->timestamp,
        &p->cam_pos.x, &p->cam_pos.y, &p->cam_pos.z,
        &p->tgt_pos.x, &p->tgt_pos.y, &p->tgt_pos.z,
        &p->rel_vec.x,  &p->rel_vec.y,  &p->rel_vec.z,
        &p->radial_drift, &p->angular_drift, &p->work_joules,
        &state, &pole, &trinary
    );
    if (n == 17) {
        p->drift_state = (DriftStateClass)state;
        p->pole_state  = (MagPole)pole;
        p->trinary     = (TrinaryState)trinary;
        p->distance    = mag_distance(p->rel_vec);
        return 1;
    }
    return 0;
}

void mag_packet_log(FILE *f, const MagPacket *p) {
    char buf[512];
    mag_packet_serialize(p, buf, sizeof(buf));
    fputs(buf, f);
    fflush(f);
}

/* ═══════════════════════════════════════════════════
 * UTILITY
 * ═══════════════════════════════════════════════════ */

double mag_timestamp(void) {
    return mag_timestamp_impl();
}

const char *mag_pole_name(MagPole p) {
    return MAG_POLE_NAMES[(int)p];
}

const char *mag_drift_state_name(DriftStateClass s) {
    return DRIFT_STATE_NAMES[(int)s];
}

const char *mag_drift_color(DriftStateClass s) {
    switch (s) {
        case DRIFT_STATE_APPROACH:   return MAG_COLOR_APPROACH;
        case DRIFT_STATE_SEPARATION: return MAG_COLOR_SEPARATION;
        case DRIFT_STATE_ANGULAR:    return MAG_COLOR_ANGULAR;
        case DRIFT_STATE_STABLE:     return MAG_COLOR_STABLE;
        default:                     return MAG_COLOR_RESET;
    }
}
