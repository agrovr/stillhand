# Run after: source ~/qnx800/qnxsdp-env.sh
QCC = qcc -Vgcc_ntox86_64
CFLAGS = -std=gnu11 -O2 -g -Wall -Wextra -Werror -D_QNX_SOURCE -fstack-protector-strong -Iinclude -Isrc
O = build/qnx
H = $(wildcard include/*.h src/*.h lib/*.h)
PROGRAMS = motor safety world intent panel guardian breakin motortest systemtest
all: $(addprefix $(O)/,$(PROGRAMS)) build/secpol.bin build/secpol-test.bin
build/secpol.bin: image/chair.secpol
	secpolcompile -o $@ $^
build/secpol-test.bin: image/chair.secpol image/test.secpol
	secpolcompile -o $@ $^
$(O)/systemtest: tests/target/systemtest.c $(H)
$(O)/motor: src/motor.c src/common.c $(H)
$(O)/safety: src/safety.c src/common.c lib/rules.c $(H)
$(O)/world: src/world.c src/common.c lib/sim.c $(H)
$(O)/intent: src/intent.c src/common.c lib/tremor.c $(H)
$(O)/panel: src/panel.c src/ws.c src/common.c $(H)
$(O)/panel: LIBS = -lsocket
$(O)/guardian: src/guardian.c src/common.c $(H)
$(O)/breakin: src/breakin.c $(H)
$(O)/motortest: tests/target/motortest.c $(H)
$(O)/%:
	@mkdir -p $(O)
	$(QCC) $(CFLAGS) $(filter %.c,$^) -o $@ -lm -lsecpol $(LIBS)
clean:
	rm -rf build/qnx
.PHONY: all clean
