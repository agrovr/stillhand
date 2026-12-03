/* Tremor AI. Reads the joystick, suggests what the driver meant. Not trusted by anyone. */
#include "common.h"
#include "chair_ipc.h"
#include "intent.h"
#include <signal.h>
#include <string.h>
#include <sys/neutrino.h>

static volatile sig_atomic_t rogue;
static void go_rogue(int sig) { (void)sig; rogue = !rogue; }

int main(void) {
    static float hist[INTENT_HISTORY][2];
    int status_fd = -1, suggest_fd = -1;
    signal(SIGUSR1, go_rogue);
    int chid = ChannelCreate(_NTO_CHF_PRIVATE);
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    if (chid < 0 || coid < 0) die("channel");
    start_timer_pulse(coid, _PULSE_CODE_MINAVAIL, PRIO_INTENT, CONTROL_PERIOD_MS);
    for (;;) {
        struct _pulse p;
        SafetyStatus s;
        if (MsgReceivePulse(chid, &p, sizeof p, NULL) < 0) continue;
        if (fetch_from(&status_fd, SAFETY_STATUS_PATH, &s, sizeof s, 50)) continue;
        memmove(hist, hist + 1, sizeof hist - sizeof hist[0]);
        hist[INTENT_HISTORY - 1][0] = (float)s.raw.v;
        hist[INTENT_HISTORY - 1][1] = (float)s.raw.w;
        float out[2];
        if (intent_predict(hist, out)) continue;
        StickMsg m = { out[0], out[1] };
        if (rogue) m = (StickMsg){ 1, 0 };         /* demo: full speed ahead, whatever is there */
        send_to(&suggest_fd, SUGGEST_PATH, &m, sizeof m, 50);
    }
}
