#include <math.h>
#include <stdio.h>
#include "intent.h"
#include "intent_cases.h"
static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("  FAIL %s:%d %s\n", __func__, __LINE__, #c); } } while (0)
int main(void) {
    CHECK(CASES == 100);
    for (int i = 0; i < CASES; i++) {
        float h[INTENT_HISTORY][2], out[2];
        for (int k = 0; k < 64; k++) h[k/2][k%2] = CASE_IN[i*64+k];
        CHECK(intent_predict(h, out) == 0);
        CHECK(fabsf(out[0]-CASE_OUT[i*2]) < 1e-5f && fabsf(out[1]-CASE_OUT[i*2+1]) < 1e-5f);
        CHECK(fabsf(out[0]) <= 1 && fabsf(out[1]) <= 1);
        h[i % 32][i % 2] = i % 3 ? NAN : INFINITY; CHECK(intent_predict(h, out) == -1);
    }
    printf("intent: %d checks, %d failed\n", checks, failed); return failed != 0;
}
