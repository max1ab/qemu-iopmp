/*
 * RISC-V IOPMP (compact-k) minimal model for virt machine.
 *
 * This work is licensed under the terms of the GNU GPL, version 2 or
 * (at your option) any later version. See the COPYING file in the
 * top-level directory.
 */

#include "qemu/osdep.h"
#include "hw/sysbus.h"
#include "qapi/error.h"

#define TYPE_RISCV_IOPMP "riscv-iopmp"
OBJECT_DECLARE_SIMPLE_TYPE(RISCVIOPMPState, RISCV_IOPMP)

#define IOPMP_REG_SIZE              0x10000

#define IOPMP_REG_VERSION           0x0000
#define IOPMP_REG_IMPLEMENTATION    0x0004
#define IOPMP_REG_HWCFG0            0x0008
#define IOPMP_REG_HWCFG1            0x000C
#define IOPMP_REG_HWCFG2            0x0010
#define IOPMP_REG_ENTRYOFFSET       0x0014

#define IOPMP_REG_MDSTALL           0x0030
#define IOPMP_REG_MDSTALLH          0x0034
#define IOPMP_REG_RRIDSCP           0x0038
#define IOPMP_REG_MDLCK             0x0040
#define IOPMP_REG_MDLCKH            0x0044
#define IOPMP_REG_MDCFGLCK          0x0048
#define IOPMP_REG_ENTRYLCK          0x004C

#define IOPMP_REG_ERR_CFG           0x0060
#define IOPMP_REG_ERR_REQINFO       0x0064
#define IOPMP_REG_ERR_REQADDR       0x0068
#define IOPMP_REG_ERR_REQADDRH      0x006C
#define IOPMP_REG_ERR_REQID         0x0070
#define IOPMP_REG_ERR_MFR           0x0074

#define IOPMP_REG_MDCFG0            0x0800
#define IOPMP_SRCMD_BASE            0x1000
#define IOPMP_ENTRY_BASE            0x1800
#define IOPMP_ENTRY_STRIDE          0x10

#define IOPMP_MODEL_COMPACT_K       0x4
#define IOPMP_MD_NUM                8
#define IOPMP_RRID_NUM              8
#define IOPMP_K                     8
#define IOPMP_ENTRY_NUM             (IOPMP_MD_NUM * IOPMP_K)
#define IOPMP_PRIO_ENTRY            IOPMP_ENTRY_NUM

#define IOPMP_HWCFG0_ENABLE         (1u << 31)
#define IOPMP_HWCFG0_MODEL          (IOPMP_MODEL_COMPACT_K << 0)
#define IOPMP_HWCFG0_TOR_EN         (1u << 4)
#define IOPMP_HWCFG0_PEIS           (1u << 14)
#define IOPMP_HWCFG0_MD_NUM         (IOPMP_MD_NUM << 24)
#define IOPMP_HWCFG0_BASE           (IOPMP_HWCFG0_MODEL | IOPMP_HWCFG0_TOR_EN | \
                                     IOPMP_HWCFG0_PEIS | IOPMP_HWCFG0_MD_NUM)

#define IOPMP_HWCFG1_VALUE          ((IOPMP_ENTRY_NUM << 16) | IOPMP_RRID_NUM)
#define IOPMP_HWCFG2_VALUE          (IOPMP_PRIO_ENTRY)
#define IOPMP_ENTRYOFFSET_VALUE     IOPMP_ENTRY_BASE
#define IOPMP_MDCFGLCK_VALUE        0x1
#define IOPMP_MDCFG0_VALUE          IOPMP_K

#define IOPMP_ENTRY_CFG_IMPL_MASK   0x7B
#define IOPMP_ERR_CFG_IMPL_MASK     0x6F

typedef struct RISCVIOPMPState {
    SysBusDevice parent_obj;

    MemoryRegion mmio;
    qemu_irq irq;

    bool hwcfg0_enable;
    uint32_t err_cfg;
    uint32_t err_reqinfo;
    uint32_t entrylck;

    uint32_t entry_addr[IOPMP_ENTRY_NUM];
    uint32_t entry_addrh[IOPMP_ENTRY_NUM];
    uint32_t entry_cfg[IOPMP_ENTRY_NUM];
} RISCVIOPMPState;

static bool iopmp_entry_offset_to_index(uint32_t offset, uint32_t *index,
                                        uint32_t *field)
{
    uint32_t rel;

    if (offset < IOPMP_ENTRY_BASE) {
        return false;
    }

    rel = offset - IOPMP_ENTRY_BASE;
    if (rel >= IOPMP_ENTRY_NUM * IOPMP_ENTRY_STRIDE) {
        return false;
    }

    *index = rel / IOPMP_ENTRY_STRIDE;
    *field = rel % IOPMP_ENTRY_STRIDE;
    return true;
}

static bool iopmp_entry_is_locked(RISCVIOPMPState *s, uint32_t index)
{
    uint32_t f = (s->entrylck >> 1) & 0xFFFF;

    return index < f;
}

static uint64_t riscv_iopmp_read(void *opaque, hwaddr addr, unsigned size)
{
    RISCVIOPMPState *s = opaque;
    uint32_t offset = addr;
    uint32_t index, field;

    switch (offset) {
    case IOPMP_REG_VERSION:
        return 0x09000001;
    case IOPMP_REG_IMPLEMENTATION:
        return 0x1;
    case IOPMP_REG_HWCFG0:
        return IOPMP_HWCFG0_BASE | (s->hwcfg0_enable ? IOPMP_HWCFG0_ENABLE : 0);
    case IOPMP_REG_HWCFG1:
        return IOPMP_HWCFG1_VALUE;
    case IOPMP_REG_HWCFG2:
        return IOPMP_HWCFG2_VALUE;
    case IOPMP_REG_ENTRYOFFSET:
        return IOPMP_ENTRYOFFSET_VALUE;

    case IOPMP_REG_MDSTALL:
    case IOPMP_REG_MDSTALLH:
    case IOPMP_REG_RRIDSCP:
    case IOPMP_REG_MDLCK:
    case IOPMP_REG_MDLCKH:
        return 0;
    case IOPMP_REG_MDCFGLCK:
        return IOPMP_MDCFGLCK_VALUE;
    case IOPMP_REG_ENTRYLCK:
        return s->entrylck;

    case IOPMP_REG_ERR_CFG:
        return s->err_cfg;
    case IOPMP_REG_ERR_REQINFO:
        return s->err_reqinfo;
    case IOPMP_REG_ERR_REQADDR:
    case IOPMP_REG_ERR_REQADDRH:
        return 0;
    case IOPMP_REG_ERR_REQID:
        return 0xFFFF0000;
    case IOPMP_REG_ERR_MFR:
        return 0;

    case IOPMP_REG_MDCFG0:
        return IOPMP_MDCFG0_VALUE;
    default:
        break;
    }

    if (offset >= IOPMP_REG_MDCFG0 + sizeof(uint32_t) &&
        offset < IOPMP_SRCMD_BASE) {
        return 0;
    }

    if (offset >= IOPMP_SRCMD_BASE && offset < IOPMP_ENTRY_BASE) {
        return 0;
    }

    if (iopmp_entry_offset_to_index(offset, &index, &field)) {
        switch (field) {
        case 0x0:
            return s->entry_addr[index];
        case 0x4:
            return s->entry_addrh[index];
        case 0x8:
            return s->entry_cfg[index];
        case 0xC:
            return 0;
        default:
            return 0;
        }
    }

    return 0;
}

static void riscv_iopmp_write(void *opaque, hwaddr addr, uint64_t value,
                              unsigned size)
{
    RISCVIOPMPState *s = opaque;
    uint32_t offset = addr;
    uint32_t index, field;
    uint32_t v = value;

    switch (offset) {
    case IOPMP_REG_HWCFG0:
        if (v & IOPMP_HWCFG0_ENABLE) {
            s->hwcfg0_enable = true;
        }
        return;
    case IOPMP_REG_HWCFG1:
    case IOPMP_REG_HWCFG2:
    case IOPMP_REG_ENTRYOFFSET:
    case IOPMP_REG_MDSTALL:
    case IOPMP_REG_MDSTALLH:
    case IOPMP_REG_RRIDSCP:
    case IOPMP_REG_MDLCK:
    case IOPMP_REG_MDLCKH:
    case IOPMP_REG_MDCFGLCK:
    case IOPMP_REG_MDCFG0:
        return;
    case IOPMP_REG_ENTRYLCK:
        if (s->entrylck & 0x1) {
            return;
        }
        if (v & 0x1) {
            s->entrylck |= 0x1;
        }
        if (((v >> 1) & 0xFFFF) > ((s->entrylck >> 1) & 0xFFFF)) {
            uint32_t f = MIN((v >> 1) & 0xFFFF, IOPMP_ENTRY_NUM);
            s->entrylck = (s->entrylck & 0x1) | (f << 1);
        }
        return;
    case IOPMP_REG_ERR_CFG:
        if (s->err_cfg & 0x1) {
            return;
        }
        if (v & 0x1) {
            s->err_cfg |= 0x1;
        }
        s->err_cfg = (s->err_cfg & 0x1) | (v & (IOPMP_ERR_CFG_IMPL_MASK & ~0x1));
        return;
    case IOPMP_REG_ERR_REQINFO:
        if (v & 0x1) {
            s->err_reqinfo &= ~0x1u;
        }
        return;
    case IOPMP_REG_ERR_REQADDR:
    case IOPMP_REG_ERR_REQADDRH:
    case IOPMP_REG_ERR_REQID:
    case IOPMP_REG_ERR_MFR:
        return;
    default:
        break;
    }

    if (offset >= IOPMP_REG_MDCFG0 + sizeof(uint32_t) &&
        offset < IOPMP_SRCMD_BASE) {
        return;
    }

    if (offset >= IOPMP_SRCMD_BASE && offset < IOPMP_ENTRY_BASE) {
        return;
    }

    if (iopmp_entry_offset_to_index(offset, &index, &field)) {
        if (iopmp_entry_is_locked(s, index)) {
            return;
        }

        switch (field) {
        case 0x0:
            s->entry_addr[index] = v;
            return;
        case 0x4:
            s->entry_addrh[index] = v;
            return;
        case 0x8:
            s->entry_cfg[index] = v & IOPMP_ENTRY_CFG_IMPL_MASK;
            return;
        case 0xC:
        default:
            return;
        }
    }
}

static const MemoryRegionOps riscv_iopmp_ops = {
    .read = riscv_iopmp_read,
    .write = riscv_iopmp_write,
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

static void riscv_iopmp_reset(DeviceState *dev)
{
    RISCVIOPMPState *s = RISCV_IOPMP(dev);

    s->hwcfg0_enable = false;
    s->err_cfg = 0;
    s->err_reqinfo = 0;
    s->entrylck = 0;
    memset(s->entry_addr, 0, sizeof(s->entry_addr));
    memset(s->entry_addrh, 0, sizeof(s->entry_addrh));
    memset(s->entry_cfg, 0, sizeof(s->entry_cfg));
}

static void riscv_iopmp_realize(DeviceState *dev, Error **errp)
{
    RISCVIOPMPState *s = RISCV_IOPMP(dev);

    memory_region_init_io(&s->mmio, OBJECT(s), &riscv_iopmp_ops, s,
                          "riscv-iopmp-mmio", IOPMP_REG_SIZE);
    sysbus_init_mmio(SYS_BUS_DEVICE(dev), &s->mmio);
    sysbus_init_irq(SYS_BUS_DEVICE(dev), &s->irq);
}

static void riscv_iopmp_class_init(ObjectClass *klass, void *data)
{
    DeviceClass *dc = DEVICE_CLASS(klass);

    dc->realize = riscv_iopmp_realize;
    device_class_set_legacy_reset(dc, riscv_iopmp_reset);
}

static const TypeInfo riscv_iopmp_info = {
    .name = TYPE_RISCV_IOPMP,
    .parent = TYPE_SYS_BUS_DEVICE,
    .instance_size = sizeof(RISCVIOPMPState),
    .class_init = riscv_iopmp_class_init,
};

static void riscv_iopmp_register_types(void)
{
    type_register_static(&riscv_iopmp_info);
}

type_init(riscv_iopmp_register_types);
