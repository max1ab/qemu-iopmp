/*
 * QTest testcase for RISC-V IOPMP (compact-k model)
 *
 * This work is licensed under the terms of the GNU GPL, version 2 or
 * (at your option) any later version.  See the COPYING file in the
 * top-level directory.
 */

#include "qemu/osdep.h"
#include "libqtest-single.h"

#define IOPMP_BASE               0x10200000
#define IOPMP_TESTDEV_BASE       0x10210000
#define TEST_TARGET_ADDR         0x80010000
#define TEST_TARGET_ADDR_2       0x80010010

#define IOPMP_REG_VERSION        0x0000
#define IOPMP_REG_IMPLEMENTATION 0x0004
#define IOPMP_REG_HWCFG0         0x0008
#define IOPMP_REG_HWCFG1         0x000C
#define IOPMP_REG_HWCFG2         0x0010
#define IOPMP_REG_ENTRYOFFSET    0x0014

#define IOPMP_REG_MDSTALL        0x0030
#define IOPMP_REG_MDSTALLH       0x0034
#define IOPMP_REG_RRIDSCP        0x0038
#define IOPMP_REG_MDLCK          0x0040
#define IOPMP_REG_MDLCKH         0x0044
#define IOPMP_REG_MDCFGLCK       0x0048
#define IOPMP_REG_ENTRYLCK       0x004C

#define IOPMP_REG_ERR_CFG        0x0060
#define IOPMP_REG_ERR_REQINFO    0x0064
#define IOPMP_REG_ERR_REQADDR    0x0068
#define IOPMP_REG_ERR_REQADDRH   0x006C
#define IOPMP_REG_ERR_REQID      0x0070
#define IOPMP_REG_ERR_MFR        0x0074

#define IOPMP_REG_MDCFG0         0x0800
#define IOPMP_SRCMD_BASE         0x1000

#define IOPMP_HWCFG0_MODEL_MASK  0xF
#define IOPMP_MODEL_COMPACT_K    0x4
#define IOPMP_HWCFG0_ENABLE      (1u << 31)
#define IOPMP_HWCFG0_PEIS        (1u << 14)

#define IOPMP_ERR_CFG_IE         (1u << 1)
#define IOPMP_ERR_CFG_IRE        (1u << 2)
#define IOPMP_ERR_CFG_IWE        (1u << 3)
#define IOPMP_ERR_CFG_RRE        (1u << 5)
#define IOPMP_ERR_CFG_RWE        (1u << 6)

#define IOPMP_ERR_REQINFO_V      (1u << 0)
#define IOPMP_ERR_REQINFO_TTYPE_SHIFT 1
#define IOPMP_ERR_REQINFO_ETYPE_SHIFT 8
#define IOPMP_ERR_REQINFO_TTYPE_MASK  (0x3u << IOPMP_ERR_REQINFO_TTYPE_SHIFT)
#define IOPMP_ERR_REQINFO_ETYPE_MASK  (0x7u << IOPMP_ERR_REQINFO_ETYPE_SHIFT)

#define IOPMP_TTYPE_READ         1
#define IOPMP_TTYPE_WRITE        2

#define IOPMP_ETYPE_READ         0x01
#define IOPMP_ETYPE_WRITE        0x02
#define IOPMP_ETYPE_PARTIAL      0x04
#define IOPMP_ETYPE_NOT_HIT      0x05
#define IOPMP_ETYPE_UNKNOWN_RRID 0x06

#define IOPMP_ENTRYOFFSET_MIN    0x1000
#define IOPMP_ENTRY_STRIDE       0x10

#define IOPMP_A_OFF              0
#define IOPMP_A_TOR              1
#define IOPMP_A_NA4              2
#define IOPMP_A_NAPOT            3

#define IOPMP_ENTRY_ADDR(i)      (0x1800 + (i) * IOPMP_ENTRY_STRIDE)
#define IOPMP_ENTRY_ADDRH(i)     (IOPMP_ENTRY_ADDR(i) + 0x4)
#define IOPMP_ENTRY_CFG(i)       (IOPMP_ENTRY_ADDR(i) + 0x8)
#define IOPMP_ENTRY_USER_CFG(i)  (IOPMP_ENTRY_ADDR(i) + 0xC)

/* r, w, a[4:3], sire, siwe */
#define IOPMP_ENTRY_CFG_IMPL_MASK 0x7B

#define IOPMP_TESTDEV_RRID       0x00
#define IOPMP_TESTDEV_ADDR_LO    0x04
#define IOPMP_TESTDEV_ADDR_HI    0x08
#define IOPMP_TESTDEV_SIZE       0x0c
#define IOPMP_TESTDEV_DATA_LO    0x10
#define IOPMP_TESTDEV_DATA_HI    0x14
#define IOPMP_TESTDEV_CMD        0x18
#define IOPMP_TESTDEV_STATUS     0x1c
#define IOPMP_TESTDEV_READ_LO    0x20
#define IOPMP_TESTDEV_READ_HI    0x24

#define IOPMP_TESTDEV_CMD_READ   1
#define IOPMP_TESTDEV_CMD_WRITE  2

static uint32_t iopmp_read32(uint64_t reg)
{
    return readl(IOPMP_BASE + reg);
}

static void iopmp_write32(uint64_t reg, uint32_t value)
{
    writel(IOPMP_BASE + reg, value);
}

static uint32_t iopmp_testdev_read32(uint64_t reg)
{
    return readl(IOPMP_TESTDEV_BASE + reg);
}

static void iopmp_testdev_write32(uint64_t reg, uint32_t value)
{
    writel(IOPMP_TESTDEV_BASE + reg, value);
}

static void iopmp_enable(void)
{
    iopmp_write32(IOPMP_REG_HWCFG0, IOPMP_HWCFG0_ENABLE);
}

static void iopmp_clear_fault(void)
{
    iopmp_write32(IOPMP_REG_ERR_REQINFO, IOPMP_ERR_REQINFO_V);
}

static void iopmp_program_entry(uint32_t index, uint64_t addr, uint32_t cfg)
{
    iopmp_write32(IOPMP_ENTRY_ADDR(index), addr & 0xffffffffu);
    iopmp_write32(IOPMP_ENTRY_ADDRH(index), addr >> 32);
    iopmp_write32(IOPMP_ENTRY_CFG(index), cfg);
}

static uint32_t iopmp_make_entry_cfg(bool rd, bool wr, uint32_t addr_mode,
                                     bool sire, bool siwe)
{
    return (rd ? 0x1 : 0) |
           (wr ? 0x2 : 0) |
           (addr_mode << 3) |
           (sire ? (1u << 5) : 0) |
           (siwe ? (1u << 6) : 0);
}

static void iopmp_testdev_set_addr(uint64_t addr)
{
    iopmp_testdev_write32(IOPMP_TESTDEV_ADDR_LO, addr & 0xffffffffu);
    iopmp_testdev_write32(IOPMP_TESTDEV_ADDR_HI, addr >> 32);
}

static uint32_t iopmp_testdev_read(uint32_t rrid, uint64_t addr, uint32_t size)
{
    iopmp_testdev_write32(IOPMP_TESTDEV_RRID, rrid);
    iopmp_testdev_set_addr(addr);
    iopmp_testdev_write32(IOPMP_TESTDEV_SIZE, size);
    iopmp_testdev_write32(IOPMP_TESTDEV_CMD, IOPMP_TESTDEV_CMD_READ);
    return iopmp_testdev_read32(IOPMP_TESTDEV_STATUS);
}

static uint32_t iopmp_testdev_write(uint32_t rrid, uint64_t addr, uint32_t size,
                                    uint64_t value)
{
    iopmp_testdev_write32(IOPMP_TESTDEV_RRID, rrid);
    iopmp_testdev_set_addr(addr);
    iopmp_testdev_write32(IOPMP_TESTDEV_SIZE, size);
    iopmp_testdev_write32(IOPMP_TESTDEV_DATA_LO, value & 0xffffffffu);
    iopmp_testdev_write32(IOPMP_TESTDEV_DATA_HI, value >> 32);
    iopmp_testdev_write32(IOPMP_TESTDEV_CMD, IOPMP_TESTDEV_CMD_WRITE);
    return iopmp_testdev_read32(IOPMP_TESTDEV_STATUS);
}

static uint64_t iopmp_testdev_get_read_data(void)
{
    uint64_t lo = iopmp_testdev_read32(IOPMP_TESTDEV_READ_LO);
    uint64_t hi = iopmp_testdev_read32(IOPMP_TESTDEV_READ_HI);

    return lo | (hi << 32);
}

static uint32_t iopmp_err_reqinfo_ttype(uint32_t reqinfo)
{
    return (reqinfo & IOPMP_ERR_REQINFO_TTYPE_MASK) >>
           IOPMP_ERR_REQINFO_TTYPE_SHIFT;
}

static uint32_t iopmp_err_reqinfo_etype(uint32_t reqinfo)
{
    return (reqinfo & IOPMP_ERR_REQINFO_ETYPE_MASK) >>
           IOPMP_ERR_REQINFO_ETYPE_SHIFT;
}

static uint16_t iopmp_hwcfg1_entry_num(void)
{
    return iopmp_read32(IOPMP_REG_HWCFG1) >> 16;
}

static void iopmp_test_reset_state(void)
{
    qtest_qmp_assert_success(global_qtest, "{ 'execute': 'system_reset' }");
    qtest_qmp_eventwait(global_qtest, "RESET");
}

static void test_iopmp_version_readable(void)
{
    /* Exact VERSION/IMPLEMENTATION values are implementation-defined. */
    (void)iopmp_read32(IOPMP_REG_VERSION);
    (void)iopmp_read32(IOPMP_REG_IMPLEMENTATION);
}

static void test_iopmp_info_register_layout(void)
{
    uint32_t hwcfg0 = iopmp_read32(IOPMP_REG_HWCFG0);
    uint32_t hwcfg1 = iopmp_read32(IOPMP_REG_HWCFG1);
    uint32_t hwcfg2 = iopmp_read32(IOPMP_REG_HWCFG2);
    uint32_t entryoffset = iopmp_read32(IOPMP_REG_ENTRYOFFSET);
    uint16_t rrid_num = hwcfg1 & 0xFFFF;
    uint16_t entry_num = hwcfg1 >> 16;
    uint16_t prio_entry = hwcfg2 & 0xFFFF;

    g_assert_cmpuint(hwcfg0 & IOPMP_HWCFG0_MODEL_MASK, ==, IOPMP_MODEL_COMPACT_K);
    g_assert_cmpuint(hwcfg0 & IOPMP_HWCFG0_PEIS, !=, 0);
    g_assert_cmpuint(rrid_num, !=, 0);
    g_assert_cmpuint(entry_num, !=, 0);
    g_assert_cmpuint(prio_entry, ==, entry_num);
    g_assert_cmpuint(entryoffset, >=, IOPMP_ENTRYOFFSET_MIN);
    g_assert_cmpuint(entryoffset & 0x3, ==, 0);
}

static void test_iopmp_hwcfg0_enable_w1ss(void)
{
    uint32_t hwcfg0 = iopmp_read32(IOPMP_REG_HWCFG0);

    g_assert_cmpuint(hwcfg0 & IOPMP_HWCFG0_ENABLE, ==, 0);

    iopmp_write32(IOPMP_REG_HWCFG0, IOPMP_HWCFG0_ENABLE);
    hwcfg0 = iopmp_read32(IOPMP_REG_HWCFG0);
    g_assert_cmpuint(hwcfg0 & IOPMP_HWCFG0_ENABLE, !=, 0);

    iopmp_write32(IOPMP_REG_HWCFG0, 0);
    hwcfg0 = iopmp_read32(IOPMP_REG_HWCFG0);
    g_assert_cmpuint(hwcfg0 & IOPMP_HWCFG0_ENABLE, !=, 0);
}

static void test_iopmp_fixed_ro_registers_ignore_writes(void)
{
    uint32_t before_hwcfg1 = iopmp_read32(IOPMP_REG_HWCFG1);
    uint32_t before_hwcfg2 = iopmp_read32(IOPMP_REG_HWCFG2);
    uint32_t before_entryoffset = iopmp_read32(IOPMP_REG_ENTRYOFFSET);

    iopmp_write32(IOPMP_REG_HWCFG1, ~before_hwcfg1);
    iopmp_write32(IOPMP_REG_HWCFG2, ~before_hwcfg2);
    iopmp_write32(IOPMP_REG_ENTRYOFFSET, ~before_entryoffset);

    g_assert_cmpuint(iopmp_read32(IOPMP_REG_HWCFG1), ==, before_hwcfg1);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_HWCFG2), ==, before_hwcfg2);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_ENTRYOFFSET), ==, before_entryoffset);
}

static void test_iopmp_unsupported_registers_read_zero(void)
{
    uint32_t regs[] = {
        IOPMP_REG_MDSTALL, IOPMP_REG_MDSTALLH, IOPMP_REG_RRIDSCP,
        IOPMP_REG_MDLCK, IOPMP_REG_MDLCKH, IOPMP_REG_ERR_MFR,
        IOPMP_SRCMD_BASE
    };
    size_t i;

    for (i = 0; i < ARRAY_SIZE(regs); i++) {
        g_assert_cmpuint(iopmp_read32(regs[i]), ==, 0);
        iopmp_write32(regs[i], 0xFFFFFFFF);
        g_assert_cmpuint(iopmp_read32(regs[i]), ==, 0);
    }
}

static void test_iopmp_mdcfglck_locked(void)
{
    uint32_t mdcfglck = iopmp_read32(IOPMP_REG_MDCFGLCK);

    /* compact-k requires MDCFGLCK.l to read as 1 */
    g_assert_cmpuint(mdcfglck & 0x1, ==, 1);
}

static void test_iopmp_mdcfg0_readonly(void)
{
    uint32_t old = iopmp_read32(IOPMP_REG_MDCFG0);

    iopmp_write32(IOPMP_REG_MDCFG0, ~old);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_MDCFG0), ==, old);
}

static void test_iopmp_mdcfg_nonzero_indices_unimplemented(void)
{
    uint32_t reg = IOPMP_REG_MDCFG0 + 4;

    g_assert_cmpuint(iopmp_read32(reg), ==, 0);
    iopmp_write32(reg, 0xFFFF);
    g_assert_cmpuint(iopmp_read32(reg), ==, 0);
}

static void test_iopmp_entry_cfg_mask_warl(void)
{
    uint32_t entry_num = iopmp_hwcfg1_entry_num();
    uint32_t i = entry_num ? (entry_num - 1) : 0;
    uint32_t reg = IOPMP_ENTRY_CFG(i);

    iopmp_write32(reg, 0xFFFFFFFF);
    g_assert_cmpuint(iopmp_read32(reg) & ~IOPMP_ENTRY_CFG_IMPL_MASK, ==, 0);
}

static void test_iopmp_entry_user_cfg_unimplemented(void)
{
    uint32_t entry_num = iopmp_hwcfg1_entry_num();
    uint32_t i = entry_num ? (entry_num - 1) : 0;
    uint32_t reg = IOPMP_ENTRY_USER_CFG(i);

    g_assert_cmpuint(iopmp_read32(reg), ==, 0);
    iopmp_write32(reg, 0xA5A5A5A5);
    g_assert_cmpuint(iopmp_read32(reg), ==, 0);
}

static void test_iopmp_err_cfg_lock_w1ss(void)
{
    uint32_t before = iopmp_read32(IOPMP_REG_ERR_CFG);
    uint32_t set_bits = (1u << 1) | (1u << 2) | (1u << 3) | (1u << 5) | (1u << 6);

    iopmp_write32(IOPMP_REG_ERR_CFG, before | set_bits);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_ERR_CFG) & set_bits, ==, set_bits);

    iopmp_write32(IOPMP_REG_ERR_CFG, iopmp_read32(IOPMP_REG_ERR_CFG) | 0x1);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_ERR_CFG) & 0x1, ==, 1);

    iopmp_write32(IOPMP_REG_ERR_CFG, 0);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_ERR_CFG) & 0x1, ==, 1);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_ERR_CFG) & set_bits, ==, set_bits);
}

static void test_iopmp_err_reqinfo_w1c(void)
{
    uint32_t before = iopmp_read32(IOPMP_REG_ERR_REQINFO);

    g_assert_cmpuint(before & 0x1, ==, 0);
    iopmp_write32(IOPMP_REG_ERR_REQINFO, 1);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_ERR_REQINFO) & 0x1, ==, 0);
}

static void test_iopmp_err_reqid_eid_default(void)
{
    uint32_t reqid = iopmp_read32(IOPMP_REG_ERR_REQID);

    g_assert_cmpuint(reqid >> 16, ==, 0xFFFF);
    (void)iopmp_read32(IOPMP_REG_ERR_REQADDR);
    (void)iopmp_read32(IOPMP_REG_ERR_REQADDRH);
}

static void test_iopmp_entrylck_monotonic_and_lock(void)
{
    uint32_t orig = iopmp_read32(IOPMP_REG_ENTRYLCK);
    uint32_t orig_f = (orig >> 1) & 0xFFFF;
    uint32_t first = orig_f + 2;
    uint32_t down = orig_f;
    uint32_t locked;

    iopmp_write32(IOPMP_REG_ENTRYLCK, first << 1);
    g_assert_cmpuint((iopmp_read32(IOPMP_REG_ENTRYLCK) >> 1) & 0xFFFF, >=, first);

    iopmp_write32(IOPMP_REG_ENTRYLCK, down << 1);
    g_assert_cmpuint((iopmp_read32(IOPMP_REG_ENTRYLCK) >> 1) & 0xFFFF, >=, first);

    iopmp_write32(IOPMP_REG_ENTRYLCK, iopmp_read32(IOPMP_REG_ENTRYLCK) | 1);
    locked = iopmp_read32(IOPMP_REG_ENTRYLCK);
    g_assert_cmpuint(locked & 1, ==, 1);

    iopmp_write32(IOPMP_REG_ENTRYLCK, ((first + 4) << 1) | 1);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_ENTRYLCK), ==, locked);
}

static void test_iopmp_default_off(void)
{
    QTestState *qts = qtest_init("-machine virt");
    g_autofree char *qtree = qtest_hmp(qts, "info qtree");

    g_assert_null(strstr(qtree, "riscv-iopmp"));

    qtest_quit(qts);
}

static void test_iopmp_access_allow_read_write(void)
{
    iopmp_test_reset_state();

    writel(TEST_TARGET_ADDR, 0x11223344);
    iopmp_program_entry(0, TEST_TARGET_ADDR,
                        iopmp_make_entry_cfg(true, true, IOPMP_A_NA4,
                                             false, false));
    iopmp_enable();

    g_assert_cmpuint(iopmp_testdev_read(0, TEST_TARGET_ADDR, 4), ==, 0);
    g_assert_cmphex(iopmp_testdev_get_read_data(), ==, 0x11223344);

    g_assert_cmpuint(iopmp_testdev_write(0, TEST_TARGET_ADDR, 4, 0x55667788), ==, 0);
    g_assert_cmphex(readl(TEST_TARGET_ADDR), ==, 0x55667788);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_ERR_REQINFO) & IOPMP_ERR_REQINFO_V, ==, 0);
}

static void test_iopmp_priority_and_permission_deny(void)
{
    uint32_t reqinfo;

    iopmp_test_reset_state();

    iopmp_program_entry(0, TEST_TARGET_ADDR,
                        iopmp_make_entry_cfg(false, false, IOPMP_A_NA4,
                                             false, false));
    iopmp_program_entry(1, TEST_TARGET_ADDR,
                        iopmp_make_entry_cfg(true, true, IOPMP_A_NA4,
                                             false, false));
    iopmp_enable();

    g_assert_cmpuint(iopmp_testdev_read(0, TEST_TARGET_ADDR, 4), !=, 0);

    reqinfo = iopmp_read32(IOPMP_REG_ERR_REQINFO);
    g_assert_cmpuint(reqinfo & IOPMP_ERR_REQINFO_V, !=, 0);
    g_assert_cmpuint(iopmp_err_reqinfo_ttype(reqinfo), ==, IOPMP_TTYPE_READ);
    g_assert_cmpuint(iopmp_err_reqinfo_etype(reqinfo), ==, IOPMP_ETYPE_READ);
    g_assert_cmphex(iopmp_read32(IOPMP_REG_ERR_REQID), ==, 0x00000000);
}

static void test_iopmp_partial_hit_and_not_hit(void)
{
    uint32_t reqinfo;

    iopmp_test_reset_state();

    iopmp_program_entry(0, TEST_TARGET_ADDR,
                        iopmp_make_entry_cfg(true, true, IOPMP_A_NA4,
                                             false, false));
    iopmp_enable();

    g_assert_cmpuint(iopmp_testdev_read(0, TEST_TARGET_ADDR, 8), !=, 0);
    reqinfo = iopmp_read32(IOPMP_REG_ERR_REQINFO);
    g_assert_cmpuint(iopmp_err_reqinfo_etype(reqinfo), ==, IOPMP_ETYPE_PARTIAL);
    g_assert_cmphex(iopmp_read32(IOPMP_REG_ERR_REQID), ==, 0x00000000);

    iopmp_clear_fault();
    g_assert_cmpuint(iopmp_testdev_read(0, TEST_TARGET_ADDR_2, 4), !=, 0);
    reqinfo = iopmp_read32(IOPMP_REG_ERR_REQINFO);
    g_assert_cmpuint(iopmp_err_reqinfo_etype(reqinfo), ==, IOPMP_ETYPE_NOT_HIT);
    g_assert_cmphex(iopmp_read32(IOPMP_REG_ERR_REQID), ==, 0xffff0000);
}

static void test_iopmp_unknown_rrid_and_first_fault_retention(void)
{
    uint32_t reqinfo;

    iopmp_test_reset_state();

    iopmp_program_entry(0, TEST_TARGET_ADDR,
                        iopmp_make_entry_cfg(false, false, IOPMP_A_NA4,
                                             false, false));
    iopmp_enable();

    g_assert_cmpuint(iopmp_testdev_read(8, TEST_TARGET_ADDR, 4), !=, 0);
    reqinfo = iopmp_read32(IOPMP_REG_ERR_REQINFO);
    g_assert_cmpuint(iopmp_err_reqinfo_etype(reqinfo), ==, IOPMP_ETYPE_UNKNOWN_RRID);
    g_assert_cmphex(iopmp_read32(IOPMP_REG_ERR_REQID), ==, 0xffff0008);
    g_assert_cmphex(iopmp_read32(IOPMP_REG_ERR_REQADDR), ==, TEST_TARGET_ADDR);

    g_assert_cmpuint(iopmp_testdev_write(0, TEST_TARGET_ADDR, 4, 0xa5), !=, 0);
    g_assert_cmpuint(iopmp_err_reqinfo_etype(iopmp_read32(IOPMP_REG_ERR_REQINFO)),
                     ==, IOPMP_ETYPE_UNKNOWN_RRID);
    g_assert_cmphex(iopmp_read32(IOPMP_REG_ERR_REQADDR), ==, TEST_TARGET_ADDR);

    iopmp_clear_fault();
    g_assert_cmpuint(iopmp_testdev_write(0, TEST_TARGET_ADDR, 4, 0xa5), !=, 0);
    reqinfo = iopmp_read32(IOPMP_REG_ERR_REQINFO);
    g_assert_cmpuint(iopmp_err_reqinfo_ttype(reqinfo), ==, IOPMP_TTYPE_WRITE);
    g_assert_cmpuint(iopmp_err_reqinfo_etype(reqinfo), ==, IOPMP_ETYPE_WRITE);
    g_assert_cmphex(iopmp_read32(IOPMP_REG_ERR_REQADDR), ==, TEST_TARGET_ADDR);
}

static void test_iopmp_irq_gating_and_suppression(void)
{
    iopmp_test_reset_state();

    qtest_irq_intercept_out_named(global_qtest, "/machine/iopmp-device",
                                  "sysbus-irq");

    iopmp_write32(IOPMP_REG_ERR_CFG, IOPMP_ERR_CFG_IE | IOPMP_ERR_CFG_IRE);
    iopmp_program_entry(0, TEST_TARGET_ADDR,
                        iopmp_make_entry_cfg(false, false, IOPMP_A_NA4,
                                             false, false));
    iopmp_enable();

    g_assert_false(get_irq(0));
    g_assert_cmpuint(iopmp_testdev_read(0, TEST_TARGET_ADDR, 4), !=, 0);
    g_assert_true(get_irq(0));

    iopmp_clear_fault();
    g_assert_false(get_irq(0));

    iopmp_program_entry(0, TEST_TARGET_ADDR,
                        iopmp_make_entry_cfg(false, false, IOPMP_A_NA4,
                                             true, false));
    g_assert_cmpuint(iopmp_testdev_read(0, TEST_TARGET_ADDR, 4), !=, 0);
    g_assert_false(get_irq(0));

    iopmp_clear_fault();
    iopmp_write32(IOPMP_REG_ERR_CFG, 0);
    g_assert_cmpuint(iopmp_testdev_read(0, TEST_TARGET_ADDR_2, 4), !=, 0);
    g_assert_false(get_irq(0));
}

static void test_iopmp_success_response_modes(void)
{
    iopmp_test_reset_state();

    writel(TEST_TARGET_ADDR, 0x12345678);
    iopmp_write32(IOPMP_REG_ERR_CFG, IOPMP_ERR_CFG_RRE | IOPMP_ERR_CFG_RWE);
    iopmp_program_entry(0, TEST_TARGET_ADDR,
                        iopmp_make_entry_cfg(false, false, IOPMP_A_NA4,
                                             false, false));
    iopmp_enable();

    g_assert_cmpuint(iopmp_testdev_read(0, TEST_TARGET_ADDR, 4), ==, 0);
    g_assert_cmpuint(iopmp_read32(IOPMP_REG_ERR_REQINFO) & IOPMP_ERR_REQINFO_V, !=, 0);

    iopmp_clear_fault();
    g_assert_cmpuint(iopmp_testdev_write(0, TEST_TARGET_ADDR, 4, 0xdeadbeef), ==, 0);
    g_assert_cmphex(readl(TEST_TARGET_ADDR), ==, 0x12345678);
}

int main(int argc, char **argv)
{
    int ret;

    g_test_init(&argc, &argv, NULL);

    qtest_add_func("/riscv-iopmp/machine/default-off", test_iopmp_default_off);

    qtest_start("-machine virt,iopmp=on");

    qtest_add_func("/riscv-iopmp/reg/version-readable", test_iopmp_version_readable);
    qtest_add_func("/riscv-iopmp/reg/info-layout", test_iopmp_info_register_layout);
    qtest_add_func("/riscv-iopmp/reg/hwcfg0-enable-w1ss", test_iopmp_hwcfg0_enable_w1ss);
    qtest_add_func("/riscv-iopmp/reg/fixed-ro-ignore-writes",
                   test_iopmp_fixed_ro_registers_ignore_writes);
    qtest_add_func("/riscv-iopmp/reg/unsupported-read-zero",
                   test_iopmp_unsupported_registers_read_zero);
    qtest_add_func("/riscv-iopmp/reg/mdcfglck-locked", test_iopmp_mdcfglck_locked);
    qtest_add_func("/riscv-iopmp/reg/mdcfg0-readonly", test_iopmp_mdcfg0_readonly);
    qtest_add_func("/riscv-iopmp/reg/mdcfg-nonzero-unimplemented",
                   test_iopmp_mdcfg_nonzero_indices_unimplemented);
    qtest_add_func("/riscv-iopmp/reg/entry-cfg-warl-mask", test_iopmp_entry_cfg_mask_warl);
    qtest_add_func("/riscv-iopmp/reg/entry-user-cfg-unimplemented",
                   test_iopmp_entry_user_cfg_unimplemented);
    qtest_add_func("/riscv-iopmp/datapath/allow-read-write",
                   test_iopmp_access_allow_read_write);
    qtest_add_func("/riscv-iopmp/datapath/priority-permission-deny",
                   test_iopmp_priority_and_permission_deny);
    qtest_add_func("/riscv-iopmp/datapath/partial-hit-and-not-hit",
                   test_iopmp_partial_hit_and_not_hit);
    qtest_add_func("/riscv-iopmp/datapath/unknown-rrid-first-fault",
                   test_iopmp_unknown_rrid_and_first_fault_retention);
    qtest_add_func("/riscv-iopmp/datapath/irq-gating-suppression",
                   test_iopmp_irq_gating_and_suppression);
    qtest_add_func("/riscv-iopmp/datapath/success-response-modes",
                   test_iopmp_success_response_modes);
    qtest_add_func("/riscv-iopmp/reg/err-cfg-lock-w1ss", test_iopmp_err_cfg_lock_w1ss);
    qtest_add_func("/riscv-iopmp/reg/err-reqinfo-w1c", test_iopmp_err_reqinfo_w1c);
    qtest_add_func("/riscv-iopmp/reg/err-reqid-default", test_iopmp_err_reqid_eid_default);
    qtest_add_func("/riscv-iopmp/reg/entrylck-monotonic-lock",
                   test_iopmp_entrylck_monotonic_and_lock);

    ret = g_test_run();
    qtest_end();

    return ret;
}
