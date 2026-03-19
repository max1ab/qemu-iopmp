CROSS_COMPILE ?= $(firstword $(foreach p,\
	riscv64-unknown-elf- riscv64-linux-gnu- riscv64-unknown-linux-gnu- \
	riscv64-none-elf- riscv64-elf-,\
	$(if $(shell command -v $(p)gcc 2>/dev/null),$(p))))

ifeq ($(CROSS_COMPILE),)
$(error Unable to find a RISC-V cross compiler. Set CROSS_COMPILE, for example CROSS_COMPILE=riscv64-unknown-elf-)
endif

CC := $(CROSS_COMPILE)gcc
OBJDUMP := $(CROSS_COMPILE)objdump

TARGET := iopmp-demo.elf
OBJS := start.o main.o

CFLAGS := -march=rv64imac -mabi=lp64 -mcmodel=medany
CFLAGS += -O2 -g -Wall -Wextra
CFLAGS += -ffreestanding -fno-builtin -fno-pic
CFLAGS += -nostdlib -nostartfiles

LDFLAGS := -T link.ld -nostdlib -nostartfiles -static

QEMU ?= ../../build/qemu-system-riscv64
QEMU_OPTS := -M virt,iopmp=on,iopmp-demo=on
QEMU_OPTS += -m 256M -bios none -nographic
QEMU_OPTS += -serial stdio -monitor none
QEMU_OPTS += -device loader,file=$(TARGET),cpu-num=0

.PHONY: all clean dump run

all: $(TARGET)

$(TARGET): $(OBJS) link.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS)

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

%.o: %.S
	$(CC) $(CFLAGS) -c -o $@ $<

dump: $(TARGET)
	$(OBJDUMP) -d $(TARGET)

run: $(TARGET)
	$(QEMU) $(QEMU_OPTS)

clean:
	rm -f $(OBJS) $(TARGET)
