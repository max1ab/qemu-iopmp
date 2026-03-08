/*
 * RISC-V IOPMP (compact-k) minimal model for virt machine.
 *
 * This work is licensed under the terms of the GNU GPL, version 2 or
 * (at your option) any later version. See the COPYING file in the
 * top-level directory.
 */

#include "qemu/osdep.h"
#include "exec/memory.h"
#include "hw/qdev-properties.h"
#include "hw/riscv/riscv-iopmp.h"
#include "hw/sysbus.h"
#include "hw/irq.h"
#include "qapi/error.h"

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
#define IOPMP_ERR_REQINFO_V         (1u << 0)
#define IOPMP_ERR_REQINFO_TTYPE_SHIFT 1
#define IOPMP_ERR_REQINFO_ETYPE_SHIFT 8

#define IOPMP_ERR_CFG_IE            (1u << 1)
#define IOPMP_ERR_CFG_IRE           (1u << 2)
#define IOPMP_ERR_CFG_IWE           (1u << 3)
#define IOPMP_ERR_CFG_RRE           (1u << 5)
#define IOPMP_ERR_CFG_RWE           (1u << 6)

#define IOPMP_ENTRY_CFG_R           (1u << 0)
#define IOPMP_ENTRY_CFG_W           (1u << 1)
#define IOPMP_ENTRY_CFG_A_SHIFT     3
#define IOPMP_ENTRY_CFG_A_MASK      (0x3u << IOPMP_ENTRY_CFG_A_SHIFT)
#define IOPMP_ENTRY_CFG_SIRE        (1u << 5)
#define IOPMP_ENTRY_CFG_SIWE        (1u << 6)

#define IOPMP_TTYPE_READ            1
#define IOPMP_TTYPE_WRITE           2

#define IOPMP_ETYPE_READ            0x01
#define IOPMP_ETYPE_WRITE           0x02
#define IOPMP_ETYPE_PARTIAL         0x04
#define IOPMP_ETYPE_NOT_HIT         0x05
#define IOPMP_ETYPE_UNKNOWN_RRID    0x06

#define IOPMP_A_OFF                 0
#define IOPMP_A_TOR                 1
#define IOPMP_A_NA4                 2
#define IOPMP_A_NAPOT               3

typedef struct RISCVIOPMPState {
    SysBusDevice parent_obj;

    MemoryRegion mmio;
    qemu_irq irq;

    bool hwcfg0_enable;
    uint32_t err_cfg;
    uint32_t err_reqinfo;
    uint32_t err_reqaddr;
    uint32_t err_reqaddrh;
    uint32_t err_reqid;
    uint32_t entrylck;
    bool err_irq_state;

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

static uint64_t iopmp_entry_addr(const RISCVIOPMPState *s, uint32_t index)
{
    return s->entry_addr[index] | ((uint64_t)s->entry_addrh[index] << 32);
}

static void iopmp_set_irq(RISCVIOPMPState *s, bool level)
{
    s->err_irq_state = level;
    qemu_set_irq(s->irq, level);
}

static bool iopmp_decode_region(const RISCVIOPMPState *s, uint32_t index,
                                uint64_t *start, uint64_t *end)
{
    uint64_t addr = iopmp_entry_addr(s, index);
    uint32_t cfg = s->entry_cfg[index];
    uint32_t mode = (cfg & IOPMP_ENTRY_CFG_A_MASK) >> IOPMP_ENTRY_CFG_A_SHIFT;
    uint64_t prev_addr;
    uint32_t ones;
    uint64_t size;

    switch (mode) {
    case IOPMP_A_OFF:
        return false;
    case IOPMP_A_TOR:
        prev_addr = (index % IOPMP_K) ? iopmp_entry_addr(s, index - 1) : 0;
        *start = prev_addr;
        *end = addr;
        return *start < *end;
    case IOPMP_A_NA4:
        *start = addr;
        *end = addr + 4;
        return true;
    case IOPMP_A_NAPOT:
        ones = cto64(addr);
        size = 1ULL << (ones + 3);
        *start = addr & ~(size - 1);
        *end = *start + size;
        return true;
    default:
        return false;
    }
}

static bool iopmp_range_matches_any(const RISCVIOPMPState *s, uint32_t index,
                                    uint64_t addr, uint32_t size)
{
    uint64_t start, end;
    uint64_t req_end = addr + size;

    if (!iopmp_decode_region(s, index, &start, &end)) {
        return false;
    }

    return addr < end && req_end > start;
}

static bool iopmp_range_matches_all(const RISCVIOPMPState *s, uint32_t index,
                                    uint64_t addr, uint32_t size)
{
    uint64_t start, end;
    uint64_t req_end = addr + size;

    if (!iopmp_decode_region(s, index, &start, &end)) {
        return false;
    }

    return addr >= start && req_end <= end;
}

static void iopmp_capture_fault(RISCVIOPMPState *s, uint32_t rrid, uint64_t addr,
                                uint32_t index, uint32_t ttype, uint32_t etype,
                                bool raise_irq)
{
    if (s->err_reqinfo & IOPMP_ERR_REQINFO_V) {
        return;
    }

    s->err_reqinfo = IOPMP_ERR_REQINFO_V |
                     (ttype << IOPMP_ERR_REQINFO_TTYPE_SHIFT) |
                     (etype << IOPMP_ERR_REQINFO_ETYPE_SHIFT);
    s->err_reqaddr = addr & 0xffffffffu;
    s->err_reqaddrh = addr >> 32;
    s->err_reqid = (MIN(rrid, 0xffffu) & 0xffffu) |
                   ((index & 0xffffu) << 16);
    iopmp_set_irq(s, raise_irq);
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
        return s->err_reqaddr;
    case IOPMP_REG_ERR_REQADDRH:
        return s->err_reqaddrh;
    case IOPMP_REG_ERR_REQID:
        return s->err_reqid;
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
            iopmp_set_irq(s, false);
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
    s->err_reqaddr = 0;
    s->err_reqaddrh = 0;
    s->err_reqid = 0xFFFF0000;
    s->entrylck = 0;
    iopmp_set_irq(s, false);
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

MemTxResult riscv_iopmp_access(RISCVIOPMPState *s, AddressSpace *as,
                               uint32_t rrid, hwaddr addr, uint32_t size,
                               bool is_write, uint8_t *buf)
{
    uint32_t ttype = is_write ? IOPMP_TTYPE_WRITE : IOPMP_TTYPE_READ;
    uint32_t etype = 0;
    uint32_t matched = 0xffffu;
    bool raise_irq = false;
    bool suppress_irq = false;
    uint32_t first, last, index;
    uint32_t cfg = 0;
    MemTxResult result = MEMTX_OK;

    if (!s->hwcfg0_enable) {
        goto access;
    }

    if (rrid >= IOPMP_RRID_NUM) {
        etype = IOPMP_ETYPE_UNKNOWN_RRID;
        goto fault;
    }

    first = rrid * IOPMP_K;
    last = first + IOPMP_K;
    for (index = first; index < last; index++) {
        if (!iopmp_range_matches_any(s, index, addr, size)) {
            continue;
        }

        matched = index;
        cfg = s->entry_cfg[index];
        if (!iopmp_range_matches_all(s, index, addr, size)) {
            etype = IOPMP_ETYPE_PARTIAL;
        } else if (is_write && !(cfg & IOPMP_ENTRY_CFG_W)) {
            etype = IOPMP_ETYPE_WRITE;
        } else if (!is_write && !(cfg & IOPMP_ENTRY_CFG_R)) {
            etype = IOPMP_ETYPE_READ;
        } else {
            goto access;
        }

        suppress_irq = is_write ? (cfg & IOPMP_ENTRY_CFG_SIWE)
                                : (cfg & IOPMP_ENTRY_CFG_SIRE);
        goto fault;
    }

    etype = IOPMP_ETYPE_NOT_HIT;

fault:
    if (is_write) {
        raise_irq = !suppress_irq &&
                    (s->err_cfg & IOPMP_ERR_CFG_IE) &&
                    (s->err_cfg & IOPMP_ERR_CFG_IWE);
        iopmp_capture_fault(s, rrid, addr, matched, ttype, etype, raise_irq);
        if (s->err_cfg & IOPMP_ERR_CFG_RWE) {
            return MEMTX_OK;
        }
    } else {
        raise_irq = !suppress_irq &&
                    (s->err_cfg & IOPMP_ERR_CFG_IE) &&
                    (s->err_cfg & IOPMP_ERR_CFG_IRE);
        iopmp_capture_fault(s, rrid, addr, matched, ttype, etype, raise_irq);
        if (s->err_cfg & IOPMP_ERR_CFG_RRE) {
            memset(buf, 0, size);
            return MEMTX_OK;
        }
    }

    return MEMTX_ERROR;

access:
    if (is_write) {
        result = address_space_write(as, addr, MEMTXATTRS_UNSPECIFIED,
                                     buf, size);
    } else {
        result = address_space_read(as, addr, MEMTXATTRS_UNSPECIFIED,
                                    buf, size);
    }

    return result;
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
