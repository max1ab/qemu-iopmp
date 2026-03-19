# IOPMP Bare-Metal Demo

This demo boots a tiny RV64 bare-metal program on the `virt` machine and uses
the existing `riscv-iopmp-testdev` requester as a guest-visible DMA-like demo
device.

The goal is to show:
- accesses succeed before IOPMP is enabled
- accesses to an allowed DRAM word still succeed after enabling IOPMP
- accesses outside the programmed window are blocked
- IOPMP fault registers capture the denied access

## Files

- `start.S`: minimal entry point and BSS clear
- `link.ld`: places the ELF at `0x80200000`
- `main.c`: UART output, IOPMP setup, and demo flow
- `Makefile`: cross-build and run helpers

## Addresses used by the demo

- UART: `0x10000000`
- IOPMP MMIO: `0x10200000`
- Demo requester MMIO: `0x10210000`
- Allowed DRAM word: `0x80400000`
- Denied DRAM word: `0x80400010`

## Build

The `Makefile` auto-detects a few common toolchain prefixes:

- `riscv64-unknown-elf-`
- `riscv64-linux-gnu-`
- `riscv64-unknown-linux-gnu-`
- `riscv64-none-elf-`
- `riscv64-elf-`

If none of these is present, override `CROSS_COMPILE` explicitly.

```sh
cd demo/iopmp
make CROSS_COMPILE=riscv64-unknown-elf-
```

## Run

Build QEMU first so that `build/qemu-system-riscv64` exists, then run:

```sh
cd demo/iopmp
make run
```

Equivalent direct command:

```sh
./build/qemu-system-riscv64 \
  -M virt,iopmp=on,iopmp-demo=on \
  -m 256M \
  -bios none \
  -nographic \
  -serial stdio \
  -monitor none \
  -device loader,file=demo/iopmp/iopmp-demo.elf,cpu-num=0
```

## Expected output

You should see a log similar to:

```text
IOPMP bare-metal demo start
...
[OK] pre-enable write succeeds
[OK] allowed read succeeds
[OK] denied read is blocked
[OK] denied write is blocked
IOPMP DEMO PASS
```

If the demo requester is not exposed, check that QEMU includes the minimal
`virt` machine change for the `iopmp-demo=on` property.
