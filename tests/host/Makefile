CFLAGS = -std=c11 -D_GNU_SOURCE -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -I../../include
B = ../../build/host
H = $(wildcard ../../include/*.h ../../lib/*.h *.h)
test: $(B)/test_safety $(B)/test_sim $(B)/test_intent
	$(B)/test_safety
	$(B)/test_sim
	$(B)/test_intent
$(B)/test_%: test_%.c ../../lib/safety.c ../../lib/sim.c ../../lib/intent.c $(H)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $< ../../lib/safety.c ../../lib/sim.c ../../lib/intent.c -lm -o $@
.PHONY: test
