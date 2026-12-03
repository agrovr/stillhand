#ifndef CHAIR_IPC_H
#define CHAIR_IPC_H
#include "chair.h"

#define MOTOR_PATH         "/dev/chairmotor"          /* write MotorCommand; safety only */
#define MOTOR_STATUS_PATH  "/dev/chairmotor_status"   /* read MotorStatus */
#define SENSORS_PATH       "/dev/chair/sensors"       /* write SensorMsg; world only */
#define JOYSTICK_PATH      "/dev/chair/joystick"      /* write StickMsg; panel only */
#define SUGGEST_PATH       "/dev/chair/suggest"       /* write StickMsg; intent only */
#define SAFETY_STATUS_PATH "/dev/chair/status"        /* read SafetyStatus */
#define WORLD_PATH         "/dev/chairworld"          /* read WorldStatus; panel may write 't' or 'r' */
#define DEMO_PATH          "/dev/chairdemo"           /* read DemoStatus; panel may write a DemoAction */

enum { UID_MOTOR = 101, UID_SAFETY, UID_WORLD, UID_INTENT, UID_PANEL };
enum { PRIO_MOTOR = 40, PRIO_SAFETY = 35, PRIO_WORLD = 30, PRIO_GUARDIAN = 25, PRIO_INTENT = 15, PRIO_PANEL = 12 };

typedef struct { double v, w; } MotorCommand;             /* m/s, rad/s */
typedef struct {
    double v, w;                    /* what the motors are doing now */
    int32_t left_ms;                /* permission remaining, 0 when stopped */
    int32_t since_ms;               /* since the last permission, -1 if never */
    uint32_t granted, expired, rejected;
} MotorStatus;

typedef struct { double range_m[RANGE_SECTORS]; double tilt_deg; } SensorMsg;
typedef struct { double v, w; } StickMsg;                 /* -1..1 */
typedef struct {
    Command raw, ai;
    SafetyOut out;
    StopReason cause;                                     /* why it last stopped, OK once it may move again */
    int cause_side;                                       /* for an obstacle: 1 ahead, -1 behind */
    double range_m[RANGE_SECTORS];
    double tilt_deg;
    int32_t raw_age_ms, ai_age_ms, sensor_age_ms;         /* -1 if never heard */
    uint32_t cycles;
} SafetyStatus;

typedef struct { double x, y, heading, v, w, tilt_deg; int32_t collided; } WorldStatus;

typedef enum {
    DEMO_KILL_AI = 'a', DEMO_HANG_AI = 'h', DEMO_ROGUE_AI = 'e', DEMO_KILL_SAFETY = 's',
    DEMO_HANG_SAFETY = 'S', DEMO_KILL_WORLD = 'w', DEMO_HANG_WORLD = 'W', DEMO_KILL_PANEL = 'p', DEMO_KILL_MOTOR = 'm', DEMO_HANG_MOTOR = 'M', DEMO_BREAK_IN = 'x'
} DemoAction;
enum { P_MOTOR, P_SAFETY, P_WORLD, P_INTENT, P_PANEL, P_COUNT };
typedef struct {
    int32_t pid[P_COUNT];            /* 0 when not running */
    uint32_t restarts[P_COUNT];
    int32_t gave_up[P_COUNT];
    int32_t break_in_tries, break_in_errno;               /* errno of the last attempt; 0 means it got in */
} DemoStatus;
#endif
