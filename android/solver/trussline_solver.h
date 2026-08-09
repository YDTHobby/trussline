/*
 * Trussline node/beam solver C API -- extraction seed.
 *
 * This boundary is intentionally C-compatible: no OGRE, STL, JNI, Android,
 * or renderer types cross it.  The current implementation contains the two
 * dominant CalcBeams/CalcNodes loops used by the Phase 1 lower-bound benchmark;
 * it is not yet the complete Actor solver.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef TRUSSLINE_SOLVER_H
#define TRUSSLINE_SOLVER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TL_PHYSICS_DT 0.0005f
#define TL_INVALID_ACTOR ((tl_actor_id)0)
#define TL_WHEEL_NODE_CAPACITY 50u

typedef struct tl_world tl_world;
typedef uint32_t tl_actor_id;

typedef struct tl_vec3
{
    float x;
    float y;
    float z;
} tl_vec3;

typedef enum tl_result
{
    TL_OK = 0,
    TL_ERR_INVALID_ARG,
    TL_ERR_OUT_OF_MEMORY,
    TL_ERR_BAD_SCENE_DATA,
    TL_ERR_ACTOR_LIMIT,
    TL_ERR_UNSUPPORTED
} tl_result;

typedef struct tl_host_callbacks
{
    void* user;
    void (*log)(void* user, int level, const char* msg);
    float (*ground_height)(void* user, float x, float z);
    tl_vec3 (*gravity)(void* user);
    float (*water_height)(void* user);
    void (*sound_event)(void* user, tl_actor_id actor, int event_id, float value);
} tl_host_callbacks;

typedef struct tl_world_desc
{
    const tl_host_callbacks* host;
    uint32_t max_actors;
    uint32_t max_nodes_per_actor;
    uint32_t max_beams_per_actor;
    /* Requests a deterministic library build. Creation returns
     * TL_ERR_UNSUPPORTED if this is nonzero in a fast-math build. */
    int deterministic;
} tl_world_desc;

typedef enum tl_node_flags
{
    TL_NODE_IMMOVABLE = 1u << 0,
    TL_NODE_NO_GROUND_CONTACT = 1u << 1,
    /* Node is part of a collision triangle; beam breakage spares nodes whose
     * live unbounded connection count would drop below 3. */
    TL_NODE_CAB = 1u << 2
} tl_node_flags;

typedef enum tl_beam_flags
{
    TL_BEAM_BOUNDED_NONE = 0,
    TL_BEAM_SHOCK1 = 1,
    TL_BEAM_TRIGGER = 2,
    TL_BEAM_SHOCK2 = 3,
    TL_BEAM_SHOCK3 = 4,
    TL_BEAM_SUPPORT = 5,
    TL_BEAM_ROPE = 6,
    TL_BEAM_DISABLED = 1u << 8
} tl_beam_flags;

typedef struct tl_node_desc
{
    tl_vec3 position;
    float mass;
    uint32_t flags; /* tl_node_flags */
} tl_node_desc;

typedef struct tl_beam_desc
{
    uint32_t node_a;
    uint32_t node_b;
    float spring;
    float damping;
    float length;
    uint32_t flags; /* tl_beam_flags */

    /* Deformation/bounds parameters. Zero means "use the seed's defaults",
     * which reproduces the pre-TLSCENE2 behavior exactly; real exports carry
     * the spawned actor's actual values. */
    float shortbound;         /* SHOCK1 compression bound (fraction of length) */
    float longbound;          /* SHOCK1 extension bound; SUPPORT break limit when > 0 */
    uint32_t beam_type;       /* 0 normal, 1 hydro, 2 virtual */
    float maxposstress;       /* compression deformation threshold (> 0) */
    float maxnegstress;       /* expansion deformation threshold (< 0) */
    float minmaxposnegstress; /* cached min(maxposstress, -maxnegstress, strength) */
    float strength;           /* breakage threshold (> 0) */
    float plastic_coef;       /* deformation plasticity, 0..1 */
    float interp_spring;      /* SHOCK1 out-of-bounds interpolation target */
    float interp_damp;        /* SHOCK1 out-of-bounds interpolation target */
} tl_beam_desc;

typedef enum tl_shock_flags
{
    TL_SHOCK_SOFTBUMP = 1u << 0
} tl_shock_flags;

/* Static shocks2/shocks3 rate parameters for one bounded beam. The progressive
 * rate math is a pure function of these values, so no shock state machine
 * crosses the ABI; trigger state deliberately stays out. */
typedef struct tl_shock_desc
{
    uint32_t beam_index; /* index into the actor's beam array */
    float springin, dampin, sprogin, dprogin;     /* shocks2 compression */
    float springout, dampout, sprogout, dprogout; /* shocks2 extension */
    float splitin, dslowin, dfastin;              /* shocks3 compression */
    float splitout, dslowout, dfastout;           /* shocks3 extension */
    float sbd_spring, sbd_damp;                   /* hard-bump fallback rates */
    uint32_t flags; /* tl_shock_flags */
} tl_shock_desc;

typedef enum tl_hydro_flags
{
    TL_HYDRO_SPEED = 1u << 0,
    TL_HYDRO_DIR = 1u << 1,
    TL_HYDRO_AILERON = 1u << 2,
    TL_HYDRO_RUDDER = 1u << 3,
    TL_HYDRO_ELEVATOR = 1u << 4,
    TL_HYDRO_REV_AILERON = 1u << 5,
    TL_HYDRO_REV_RUDDER = 1u << 6,
    TL_HYDRO_REV_ELEVATOR = 1u << 7
} tl_hydro_flags;

/* One steering/actuator beam ('hydros' in truck format). Entries flagged
 * has_animators are skipped by the kernel (animators read aircraft/engine
 * state that does not exist here); entries with inertia curves run without
 * them, since the curve-less production inertia is a pure pass-through. */
typedef struct tl_hydro_desc
{
    uint32_t beam_index; /* index into the actor's beam array */
    float ref_length;    /* idle length in meters */
    float speed;         /* rate of change */
    uint32_t flags;      /* tl_hydro_flags */
    uint32_t has_animators;
    float inertia_start_delay; /* metadata only; unused without curves */
    float inertia_stop_delay;  /* metadata only; unused without curves */
    uint32_t inertia_has_curves;
} tl_hydro_desc;

typedef enum tl_wheel_braking
{
    TL_WHEEL_BRAKING_NONE = 0,
    TL_WHEEL_BRAKING_FOOT_HAND = 1,
    TL_WHEEL_BRAKING_FOOT_HAND_SKID_LEFT = 2,
    TL_WHEEL_BRAKING_FOOT_HAND_SKID_RIGHT = 3,
    TL_WHEEL_BRAKING_FOOT_ONLY = 4
} tl_wheel_braking;

typedef enum tl_wheel_propulsion
{
    TL_WHEEL_PROPULSION_NONE = 0,
    TL_WHEEL_PROPULSION_FORWARD = 1,
    TL_WHEEL_PROPULSION_BACKWARD = 2
} tl_wheel_propulsion;

/* Spawn-time inputs consumed by the production Actor::CalcWheels path.
 * The fixed node-index capacity mirrors wheel_t::wh_nodes and keeps the
 * TLSCENE5 record fixed-size without exposing a C++ pointer. */
typedef struct tl_wheel_desc
{
    uint32_t node_count;
    uint32_t nodes[TL_WHEEL_NODE_CAPACITY];
    uint32_t arm_node;
    uint32_t near_attach_node;
    uint32_t axis_node_0;
    uint32_t axis_node_1;
    uint32_t braking;   /* tl_wheel_braking */
    uint32_t propulsion; /* tl_wheel_propulsion */
    float radius;
    float mass;
} tl_wheel_desc;

typedef struct tl_actor_desc
{
    const tl_node_desc* nodes;
    size_t node_count;
    const tl_beam_desc* beams;
    size_t beam_count;
    /* Optional; SHOCK2/SHOCK3 beams without an entry fall back to plain
     * spring/damper behavior. */
    const tl_shock_desc* shocks;
    size_t shock_count;
    /* Optional; without entries the steering control has no effect. */
    const tl_hydro_desc* hydros;
    size_t hydro_count;
    /* Optional serialized production-wheel state. The extraction seed does
     * not implement wheels and returns TL_ERR_UNSUPPORTED when this is nonzero;
     * the production Actor harness consumes it directly. */
    const tl_wheel_desc* wheels;
    size_t wheel_count;
    tl_vec3 spawn_position;
    float spawn_rotation_y;
} tl_actor_desc;

typedef enum tl_control
{
    TL_CTRL_THROTTLE = 0,
    TL_CTRL_BRAKE,
    TL_CTRL_STEER,
    TL_CTRL_CLUTCH,
    TL_CTRL_HANDBRAKE,
    TL_CTRL_HYDRO,
    TL_CTRL_COUNT
} tl_control;

typedef struct tl_actor_state
{
    tl_vec3 position;
    tl_vec3 velocity;
    float engine_rpm;
    float wheel_speed;
    int gear;
    uint32_t node_count;
    uint32_t beam_count;
    uint32_t broken_beam_count;
} tl_actor_state;

typedef struct tl_perf_stats
{
    double last_step_ms;
    double avg_step_ms;
    uint32_t active_actors;
    uint32_t total_nodes;
    uint32_t total_beams;
} tl_perf_stats;

tl_world* tl_world_create(const tl_world_desc* desc, tl_result* out_err);
void tl_world_destroy(tl_world* world);

tl_actor_id tl_actor_spawn(tl_world* world, const tl_actor_desc* desc, tl_result* out_err);
tl_result tl_actor_remove(tl_world* world, tl_actor_id id);

/* Runs whole 0.5 ms substeps and retains fractional time. If the accumulated
 * work exceeds max_substeps, the excess whole steps are discarded deliberately
 * so a resumed mobile process cannot enter an unbounded catch-up spiral. */
tl_result tl_world_step(tl_world* world, float wall_dt_seconds,
                        uint32_t max_substeps, uint32_t* out_substeps_run);

tl_result tl_actor_set_control(tl_world* world, tl_actor_id id,
                               tl_control control, float value);
tl_result tl_actor_set_gear(tl_world* world, tl_actor_id id, int gear);

/* Readback copies state into caller-owned memory. The caller must still
 * serialize readback against tl_world_step; this seed does not add locks. */
tl_result tl_actor_read_nodes(const tl_world* world, tl_actor_id id,
                              tl_vec3* out_positions, size_t capacity,
                              size_t* out_written);
tl_result tl_actor_read_state(const tl_world* world, tl_actor_id id,
                              tl_actor_state* out_state);

void tl_world_get_perf(const tl_world* world, tl_perf_stats* out_stats);
const char* tl_build_info(void);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* TRUSSLINE_SOLVER_H */
