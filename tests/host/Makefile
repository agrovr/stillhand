CFLAGS = -std=c11 -D_GNU_SOURCE -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -I../../include
B = ../../build/host
test: $(B)/test_safety
	$(B)/test_safety
$(B)/test_safety: test_safety.c ../../lib/safety.c ../../include/chair.h
	mkdir -p $(B)
	$(CC) $(CFLAGS) test_safety.c ../../lib/safety.c -lm -o $@
.PHONY: test
