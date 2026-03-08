#ifndef HW_RISCV_IOPMP_H
#define HW_RISCV_IOPMP_H

#include "exec/memory.h"
#include "hw/sysbus.h"

#define TYPE_RISCV_IOPMP "riscv-iopmp"
OBJECT_DECLARE_SIMPLE_TYPE(RISCVIOPMPState, RISCV_IOPMP)

MemTxResult riscv_iopmp_access(RISCVIOPMPState *s, AddressSpace *as,
                               uint32_t rrid, hwaddr addr, uint32_t size,
                               bool is_write, uint8_t *buf);

#endif
