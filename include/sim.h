#ifndef SIM_H
#define SIM_H
#include <stdbool.h>
#include "chair.h"
#define CHAIR_RADIUS   0.35   /* m, the simulated chair is a circle */
#define SIM_ACCEL      2.0    /* m/s^2; stronger than BRAKE_PLANNED assumes */
#define SIM_TURN_ACCEL 6.0    /* rad/s^2 */
#define SIM_RANGE_MAX  4.0    /* m */
typedef struct { double x1, y1, x2, y2; } Wall;
typedef struct {
    double x, y, heading;      /* m, rad; heading 0 is +x, clockwise positive, y down */
    double v, w;               /* actual speed */
    bool collided;
    const Wall *walls; int n_walls;
} Sim;
extern const Wall SIM_ROOM[];
extern const int SIM_ROOM_N;
void sim_init(Sim *s);
void sim_step(Sim *s, double v_cmd, double w_cmd, double dt);
void sim_ranges(const Sim *s, double out[RANGE_SECTORS]);
#endif
