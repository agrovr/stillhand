CC = qcc -Vgcc_ntox86_64 -O2 -Wall -Wextra -Werror -D_QNX_SOURCE
ACCEL = $(shell [ -w /dev/kvm ] && echo -accel kvm -cpu host || echo -accel tcg)

all: lab.ifs

motor: motor.c
	$(CC) -o $@ $<

driver: driver.c
	$(CC) -o $@ $<

lab.ifs: lab.build motor driver
	mkifs lab.build lab.ifs

run: lab.ifs
	qemu-system-x86_64 $(ACCEL) -m 512 -kernel lab.ifs -nographic -no-reboot

clean:
	rm -f motor driver lab.ifs

.PHONY: all run clean
