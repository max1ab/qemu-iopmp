/*
 * Minimal requester for RISC-V IOPMP datapath testing and demos.
 *
 * This work is licensed under the terms of the GNU GPL, version 2 or
 * (at your option) any later version. See the COPYING file in the
 * top-level directory.
 */

#include "qemu/osdep.h"
#include "exec/address-spaces.h"
#include "hw/qdev-properties.h"
#include "hw/riscv/riscv-iopmp.h"
#include "hw/sysbus.h"

#define TYPE_RISCV_IOPMP_TESTDEV "riscv-iopmp-testdev"
OBJECT_DECLARE_SIMPLE_TYPE(RISCVIOPMPTestDevState, RISCV_IOPMP_TESTDEV)

#define IOPMP_TESTDEV_REG_RRID     0x00
#define IOPMP_TESTDEV_REG_ADDR_LO  0x04
#define IOPMP_TESTDEV_REG_ADDR_HI  0x08
#define IOPMP_TESTDEV_REG_SIZE     0x0c
#define IOPMP_TESTDEV_REG_DATA_LO  0x10
#define IOPMP_TESTDEV_REG_DATA_HI  0x14
#define IOPMP_TESTDEV_REG_CMD      0x18
#define IOPMP_TESTDEV_REG_STATUS   0x1c
#define IOPMP_TESTDEV_REG_READ_LO  0x20
#define IOPMP_TESTDEV_REG_READ_HI  0x24
#define IOPMP_TESTDEV_SIZE         0x1000

#define IOPMP_TESTDEV_CMD_READ     1
#define IOPMP_TESTDEV_CMD_WRITE    2

typedef struct RISCVIOPMPTestDevState {
    SysBusDevice parent_obj;

    MemoryRegion mmio;
    RISCVIOPMPState *iopmp;
    uint32_t rrid;
    uint32_t addr_lo;
    uint32_t addr_hi;
    uint32_t size;
    uint32_t data_lo;
    uint32_t data_hi;
    uint32_t status;
    uint32_t read_lo;
    uint32_t read_hi;
} RISCVIOPMPTestDevState;

static void riscv_iopmp_testdev_do_access(RISCVIOPMPTestDevState *s, bool is_write)
{
    uint64_t addr = s->addr_lo | ((uint64_t)s->addr_hi << 32);
    uint64_t value = s->data_lo | ((uint64_t)s->data_hi << 32);
    uint8_t buf[8] = {};
    MemTxResult result;

    if (!s->iopmp || s->size > sizeof(buf) || !s->size) {
        s->status = MEMTX_ERROR;
        return;
    }

    memcpy(buf, &value, sizeof(value));
    result = riscv_iopmp_access(s->iopmp, &address_space_memory,
                                s->rrid, addr, s->size, is_write, buf);
    s->status = result;
    if (!is_write && result == MEMTX_OK) {
        memcpy(&value, buf, sizeof(value));
        s->read_lo = value & 0xffffffffu;
        s->read_hi = value >> 32;
    }
}

static uint64_t riscv_iopmp_testdev_read(void *opaque, hwaddr offset, unsigned size)
{
    RISCVIOPMPTestDevState *s = opaque;

    switch (offset) {
    case IOPMP_TESTDEV_REG_RRID:
        return s->rrid;
    case IOPMP_TESTDEV_REG_ADDR_LO:
        return s->addr_lo;
    case IOPMP_TESTDEV_REG_ADDR_HI:
        return s->addr_hi;
    case IOPMP_TESTDEV_REG_SIZE:
        return s->size;
    case IOPMP_TESTDEV_REG_DATA_LO:
        return s->data_lo;
    case IOPMP_TESTDEV_REG_DATA_HI:
        return s->data_hi;
    case IOPMP_TESTDEV_REG_STATUS:
        return s->status;
    case IOPMP_TESTDEV_REG_READ_LO:
        return s->read_lo;
    case IOPMP_TESTDEV_REG_READ_HI:
        return s->read_hi;
    default:
        return 0;
    }
}

static void riscv_iopmp_testdev_write(void *opaque, hwaddr offset,
                                      uint64_t value, unsigned size)
{
    RISCVIOPMPTestDevState *s = opaque;

    switch (offset) {
    case IOPMP_TESTDEV_REG_RRID:
        s->rrid = value;
        break;
    case IOPMP_TESTDEV_REG_ADDR_LO:
        s->addr_lo = value;
        break;
    case IOPMP_TESTDEV_REG_ADDR_HI:
        s->addr_hi = value;
        break;
    case IOPMP_TESTDEV_REG_SIZE:
        s->size = value;
        break;
    case IOPMP_TESTDEV_REG_DATA_LO:
        s->data_lo = value;
        break;
    case IOPMP_TESTDEV_REG_DATA_HI:
        s->data_hi = value;
        break;
    case IOPMP_TESTDEV_REG_CMD:
        if (value == IOPMP_TESTDEV_CMD_READ) {
            riscv_iopmp_testdev_do_access(s, false);
        } else if (value == IOPMP_TESTDEV_CMD_WRITE) {
            riscv_iopmp_testdev_do_access(s, true);
        } else {
            s->status = MEMTX_ERROR;
        }
        break;
    default:
        break;
    }
}

static const MemoryRegionOps riscv_iopmp_testdev_ops = {
    .read = riscv_iopmp_testdev_read,
    .write = riscv_iopmp_testdev_write,
    .endianness = DEVICE_LITTLE_ENDIAN,
    .valid = {
        .min_access_size = 4,
        .max_access_size = 4,
    },
    .impl = {
        .min_access_size = 4,
        .max_access_size = 4,
    },
};

static void riscv_iopmp_testdev_reset(DeviceState *dev)
{
    RISCVIOPMPTestDevState *s = RISCV_IOPMP_TESTDEV(dev);

    s->rrid = 0;
    s->addr_lo = 0;
    s->addr_hi = 0;
    s->size = 0;
    s->data_lo = 0;
    s->data_hi = 0;
    s->status = 0;
    s->read_lo = 0;
    s->read_hi = 0;
}

static void riscv_iopmp_testdev_init(Object *obj)
{
    RISCVIOPMPTestDevState *s = RISCV_IOPMP_TESTDEV(obj);

    memory_region_init_io(&s->mmio, obj, &riscv_iopmp_testdev_ops, s,
                          TYPE_RISCV_IOPMP_TESTDEV, IOPMP_TESTDEV_SIZE);
    sysbus_init_mmio(SYS_BUS_DEVICE(obj), &s->mmio);
}

static Property riscv_iopmp_testdev_props[] = {
    DEFINE_PROP_LINK("iopmp", RISCVIOPMPTestDevState, iopmp,
                     TYPE_RISCV_IOPMP, RISCVIOPMPState *),
};

static void riscv_iopmp_testdev_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    device_class_set_props(dc, riscv_iopmp_testdev_props);
    device_class_set_legacy_reset(dc, riscv_iopmp_testdev_reset);
}

static const TypeInfo riscv_iopmp_testdev_info = {
    .name = TYPE_RISCV_IOPMP_TESTDEV,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(RISCVIOPMPTestDevState),
    .instance_init = riscv_iopmp_testdev_init,
    .class_init = riscv_iopmp_testdev_class_init,
};

static void riscv_iopmp_testdev_register_types(void)
{
    type_register_static(&riscv_iopmp_testdev_info);
}

type_init(riscv_iopmp_testdev_register_types);
