#ifndef CHAIR_H
#define CHAIR_H
#include <stdbool.h>
#include <stdint.h>

#define CONTROL_PERIOD_MS   20
#define PERMIT_MS          100
#define INPUT_STALE_MS     100
#define SENSOR_STALE_MS    100
#define AI_STALE_MS        100
#define CENTRE_STOP_MS     100   /* released this long: output is zero */
#define CENTRE_REARM_MS    200   /* released this long: a latched stop clears */
#define SPEED_MAX          1.5   /* m/s */
#define SPEED_REDUCED      0.5   /* m/s, without a usable AI suggestion */
#define TURN_MAX           1.5   /* rad/s */
#define BRAKE_PLANNED      1.5   /* m/s^2 */
#define OBSTACLE_MARGIN    0.30  /* m */
#define REACTION_S         0.22  /* oldest sensor reading + motor permission + one period */
#define SPEED_MIN          0.05  /* m/s; a slower limit counts as a stop */
#define TILT_STOP_DEG      10.0
#define CENTRE_BAND        0.05
#define RANGE_SECTORS      8     /* 45 degree cones, 0 ahead, clockwise */
#define RAW_HISTORY        13    /* 260 ms of control periods */

typedef enum {
    OK, LIMITED_NO_AI, LIMITED_OBSTACLE,
    STOP_INPUT, STOP_SENSOR, STOP_OBSTACLE, STOP_TILT, STOP_NEED_CENTRE
} StopReason;

/* v: forward positive, w: clockwise positive; both -1..1 */
typedef struct { double v, w; uint64_t t_ms; } Command;

typedef struct {
    uint64_t now_ms;
    Command raw, ai;
    double range_m[RANGE_SECTORS];  /* body edge to nearest obstacle in the cone */
    uint64_t sensor_t_ms;
    double tilt_deg;
} SafetyIn;

typedef struct { double v, w; StopReason reason; int side; } SafetyOut;  /* m/s, rad/s; side of the obstacle: 1 ahead, -1 behind */

typedef struct {
    bool armed;
    bool centred;
    uint64_t centred_since_ms;
    uint64_t last_ms;
    Command hist[RAW_HISTORY];
    int hist_n, hist_i;
} SafetyState;

/* A zeroed SafetyState is a valid start: stopped until the joystick is released. */
SafetyOut safety_step(SafetyState *s, const SafetyIn *in);
/* Fastest speed from which the chair still stops OBSTACLE_MARGIN short. */
double safety_speed_limit(double clearance_m);
#endif
