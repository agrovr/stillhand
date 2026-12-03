#ifndef INTENT_H
#define INTENT_H
#define INTENT_HISTORY 32      /* joystick samples, oldest first, 20 ms apart */
/* Estimates where the driver means to push. Returns 0, or -1 if any input is not finite. */
int intent_predict(const float hist[INTENT_HISTORY][2], float out[2]);
#endif
