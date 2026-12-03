#include "intent.h"
#include <math.h>
#include "intent_weights.h"

#define N_IN (INTENT_HISTORY * 2)

static void layer(const float *w, const float *b, const float *in, int n_in, float *out, int n_out) {
    for (int r = 0; r < n_out; r++) {
        float sum = b[r];
        for (int c = 0; c < n_in; c++) sum += w[r * n_in + c] * in[c];
        out[r] = sum;
    }
}

int intent_predict(const float hist[INTENT_HISTORY][2], float out[2]) {
    float in[N_IN], a[N1], b[N2];
    for (int i = 0; i < N_IN; i++) {
        in[i] = hist[i / 2][i % 2];
        if (!isfinite(in[i])) return -1;
    }
    layer(W0, B0, in, N_IN, a, N1);
    for (int i = 0; i < N1; i++) a[i] = tanhf(a[i]);
    layer(W1, B1, a, N1, b, N2);
    for (int i = 0; i < N2; i++) b[i] = tanhf(b[i]);
    layer(W2, B2, b, N2, out, 2);
    for (int i = 0; i < 2; i++) out[i] = fmaxf(-1, fminf(1, out[i]));
    return 0;
}
