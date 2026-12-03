CFLAGS = -std=c11 -D_GNU_SOURCE -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -I../../include
B = ../../build/host
H = $(wildcard ../../include/*.h ../../lib/*.h *.h)
test: $(B)/test_safety $(B)/test_sim $(B)/test_intent
	$(B)/test_safety
	$(B)/test_sim
	$(B)/test_intent
$(B)/test_%: test_%.c ../../lib/rules.c ../../lib/sim.c ../../lib/tremor.c $(H)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $< ../../lib/rules.c ../../lib/sim.c ../../lib/tremor.c -lm -o $@
.PHONY: test
