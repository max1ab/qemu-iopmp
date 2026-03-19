#include <stdbool.h>
#include <stdint.h>

#define UART0_BASE               0x10000000UL
#define UART_RHR                 0x00
#define UART_THR                 0x00
#define UART_IER                 0x01
#define UART_FCR                 0x02
#define UART_LCR                 0x03
#define UART_LSR                 0x05
#define UART_LSR_THRE            (1u << 5)

#define IOPMP_BASE               0x10200000UL
#define IOPMP_DEMO_BASE          0x10210000UL

#define IOPMP_REG_HWCFG0         0x0008
#define IOPMP_REG_ERR_REQINFO    0x0064
#define IOPMP_REG_ERR_REQADDR    0x0068
#define IOPMP_REG_ERR_REQID      0x0070

#define IOPMP_HWCFG0_ENABLE      (1u << 31)

#define IOPMP_ERR_REQINFO_V      (1u << 0)
#define IOPMP_ERR_REQINFO_TTYPE_SHIFT 1
#define IOPMP_ERR_REQINFO_ETYPE_SHIFT 8
#define IOPMP_ERR_REQINFO_TTYPE_MASK  (0x3u << IOPMP_ERR_REQINFO_TTYPE_SHIFT)
#define IOPMP_ERR_REQINFO_ETYPE_MASK  (0x7u << IOPMP_ERR_REQINFO_ETYPE_SHIFT)

#define IOPMP_TTYPE_READ         1
#define IOPMP_TTYPE_WRITE        2

#define IOPMP_ETYPE_NOT_HIT      0x05

#define IOPMP_A_NA4              2
#define IOPMP_ENTRY_STRIDE       0x10
#define IOPMP_ENTRY_ADDR(i)      (0x1800 + (i) * IOPMP_ENTRY_STRIDE)
#define IOPMP_ENTRY_ADDRH(i)     (IOPMP_ENTRY_ADDR(i) + 0x4)
#define IOPMP_ENTRY_CFG(i)       (IOPMP_ENTRY_ADDR(i) + 0x8)

#define IOPMP_DEMO_RRID          0x00
#define IOPMP_DEMO_ADDR_LO       0x04
#define IOPMP_DEMO_ADDR_HI       0x08
#define IOPMP_DEMO_SIZE          0x0c
#define IOPMP_DEMO_DATA_LO       0x10
#define IOPMP_DEMO_DATA_HI       0x14
#define IOPMP_DEMO_CMD           0x18
#define IOPMP_DEMO_STATUS        0x1c
#define IOPMP_DEMO_READ_LO       0x20
#define IOPMP_DEMO_READ_HI       0x24

#define IOPMP_DEMO_CMD_READ      1
#define IOPMP_DEMO_CMD_WRITE     2

#define DEMO_ALLOWED_ADDR        0x80400000UL
#define DEMO_DENIED_ADDR         0x80400010UL
#define INITIAL_ALLOWED_VALUE    0x11223344U
#define INITIAL_DENIED_VALUE     0x55667788U
#define ALLOWED_WRITE_VALUE      0xa5a55a5aU
#define PRE_ENABLE_WRITE_VALUE   0xc001d00dU
#define DENIED_WRITE_VALUE       0xdeadc0deU

static unsigned int failures;

static inline void mmio_write8(uintptr_t addr, uint8_t value)
{
    *(volatile uint8_t *)addr = value;
}

static inline uint8_t mmio_read8(uintptr_t addr)
{
    return *(volatile uint8_t *)addr;
}

static inline void mmio_write32(uintptr_t addr, uint32_t value)
{
    *(volatile uint32_t *)addr = value;
}

static inline uint32_t mmio_read32(uintptr_t addr)
{
    return *(volatile uint32_t *)addr;
}

static inline void dram_write32(uintptr_t addr, uint32_t value)
{
    *(volatile uint32_t *)addr = value;
}

static inline uint32_t dram_read32(uintptr_t addr)
{
    return *(volatile uint32_t *)addr;
}

static void uart_init(void)
{
    mmio_write8(UART0_BASE + UART_IER, 0x00);
    mmio_write8(UART0_BASE + UART_LCR, 0x03);
    mmio_write8(UART0_BASE + UART_FCR, 0x01);
}

static void uart_putc(char c)
{
    if (c == '\n') {
        uart_putc('\r');
    }

    while ((mmio_read8(UART0_BASE + UART_LSR) & UART_LSR_THRE) == 0) {
    }

    mmio_write8(UART0_BASE + UART_THR, (uint8_t)c);
}

static void uart_puts(const char *s)
{
    while (*s) {
        uart_putc(*s++);
    }
}

static void uart_put_hex32(uint32_t value)
{
    static const char hex[] = "0123456789abcdef";
    int shift;

    uart_puts("0x");
    for (shift = 28; shift >= 0; shift -= 4) {
        uart_putc(hex[(value >> shift) & 0xf]);
    }
}

static void uart_put_hex64(uint64_t value)
{
    static const char hex[] = "0123456789abcdef";
    int shift;

    uart_puts("0x");
    for (shift = 60; shift >= 0; shift -= 4) {
        uart_putc(hex[(value >> shift) & 0xf]);
    }
}

static void report_ok(const char *label)
{
    uart_puts("[OK] ");
    uart_puts(label);
    uart_puts("\n");
}

static void report_fail(const char *label)
{
    failures++;
    uart_puts("[FAIL] ");
    uart_puts(label);
    uart_puts("\n");
}

static void expect_true(const char *label, bool cond)
{
    if (cond) {
        report_ok(label);
    } else {
        report_fail(label);
    }
}

static void expect_u32(const char *label, uint32_t expected, uint32_t actual)
{
    if (expected == actual) {
        report_ok(label);
        return;
    }

    failures++;
    uart_puts("[FAIL] ");
    uart_puts(label);
    uart_puts(" expected=");
    uart_put_hex32(expected);
    uart_puts(" actual=");
    uart_put_hex32(actual);
    uart_puts("\n");
}

static void expect_status_ok(const char *label, uint32_t status)
{
    expect_u32(label, 0, status);
}

static void expect_status_fail(const char *label, uint32_t status)
{
    expect_true(label, status != 0);
}

static void iopmp_write32(uint32_t reg, uint32_t value)
{
    mmio_write32(IOPMP_BASE + reg, value);
}

static uint32_t iopmp_read32(uint32_t reg)
{
    return mmio_read32(IOPMP_BASE + reg);
}

static void iopmp_program_entry(uint32_t index, uint64_t addr, uint32_t cfg)
{
    iopmp_write32(IOPMP_ENTRY_ADDR(index), (uint32_t)addr);
    iopmp_write32(IOPMP_ENTRY_ADDRH(index), (uint32_t)(addr >> 32));
    iopmp_write32(IOPMP_ENTRY_CFG(index), cfg);
}

static uint32_t iopmp_make_entry_cfg(bool rd, bool wr, uint32_t addr_mode)
{
    return (rd ? 0x1 : 0) |
           (wr ? 0x2 : 0) |
           (addr_mode << 3);
}

static void iopmp_enable(void)
{
    iopmp_write32(IOPMP_REG_HWCFG0, IOPMP_HWCFG0_ENABLE);
}

static void iopmp_clear_fault(void)
{
    iopmp_write32(IOPMP_REG_ERR_REQINFO, IOPMP_ERR_REQINFO_V);
}

static uint32_t iopmp_reqinfo_ttype(uint32_t reqinfo)
{
    return (reqinfo & IOPMP_ERR_REQINFO_TTYPE_MASK) >>
           IOPMP_ERR_REQINFO_TTYPE_SHIFT;
}

static uint32_t iopmp_reqinfo_etype(uint32_t reqinfo)
{
    return (reqinfo & IOPMP_ERR_REQINFO_ETYPE_MASK) >>
           IOPMP_ERR_REQINFO_ETYPE_SHIFT;
}

static void demo_write32(uint32_t reg, uint32_t value)
{
    mmio_write32(IOPMP_DEMO_BASE + reg, value);
}

static uint32_t demo_read32(uint32_t reg)
{
    return mmio_read32(IOPMP_DEMO_BASE + reg);
}

static void demo_set_addr(uint64_t addr)
{
    demo_write32(IOPMP_DEMO_ADDR_LO, (uint32_t)addr);
    demo_write32(IOPMP_DEMO_ADDR_HI, (uint32_t)(addr >> 32));
}

static uint32_t demo_access_read(uint32_t rrid, uint64_t addr, uint32_t size)
{
    demo_write32(IOPMP_DEMO_RRID, rrid);
    demo_set_addr(addr);
    demo_write32(IOPMP_DEMO_SIZE, size);
    demo_write32(IOPMP_DEMO_CMD, IOPMP_DEMO_CMD_READ);
    return demo_read32(IOPMP_DEMO_STATUS);
}

static uint32_t demo_access_write(uint32_t rrid, uint64_t addr, uint32_t size,
                                  uint64_t value)
{
    demo_write32(IOPMP_DEMO_RRID, rrid);
    demo_set_addr(addr);
    demo_write32(IOPMP_DEMO_SIZE, size);
    demo_write32(IOPMP_DEMO_DATA_LO, (uint32_t)value);
    demo_write32(IOPMP_DEMO_DATA_HI, (uint32_t)(value >> 32));
    demo_write32(IOPMP_DEMO_CMD, IOPMP_DEMO_CMD_WRITE);
    return demo_read32(IOPMP_DEMO_STATUS);
}

static uint64_t demo_get_read_data(void)
{
    uint64_t lo = demo_read32(IOPMP_DEMO_READ_LO);
    uint64_t hi = demo_read32(IOPMP_DEMO_READ_HI);

    return lo | (hi << 32);
}

static void print_fault_info(const char *prefix)
{
    uint32_t reqinfo = iopmp_read32(IOPMP_REG_ERR_REQINFO);
    uint32_t reqaddr = iopmp_read32(IOPMP_REG_ERR_REQADDR);
    uint32_t reqid = iopmp_read32(IOPMP_REG_ERR_REQID);

    uart_puts(prefix);
    uart_puts(": reqinfo=");
    uart_put_hex32(reqinfo);
    uart_puts(" reqaddr=");
    uart_put_hex32(reqaddr);
    uart_puts(" reqid=");
    uart_put_hex32(reqid);
    uart_puts("\n");
}

int main(void)
{
    uint32_t status;
    uint32_t reqinfo;

    uart_init();

    uart_puts("IOPMP bare-metal demo start\n");
    uart_puts("iopmp=");
    uart_put_hex64(IOPMP_BASE);
    uart_puts(" demo-dev=");
    uart_put_hex64(IOPMP_DEMO_BASE);
    uart_puts("\n");

    dram_write32(DEMO_ALLOWED_ADDR, INITIAL_ALLOWED_VALUE);
    dram_write32(DEMO_DENIED_ADDR, INITIAL_DENIED_VALUE);

    uart_puts("Step 1: access before enabling IOPMP\n");
    status = demo_access_write(0, DEMO_DENIED_ADDR, 4, PRE_ENABLE_WRITE_VALUE);
    expect_status_ok("pre-enable write succeeds", status);
    expect_u32("pre-enable write updates DRAM",
               PRE_ENABLE_WRITE_VALUE, dram_read32(DEMO_DENIED_ADDR));

    status = demo_access_read(0, DEMO_DENIED_ADDR, 4);
    expect_status_ok("pre-enable read succeeds", status);
    expect_u32("pre-enable read returns DRAM value",
               PRE_ENABLE_WRITE_VALUE, (uint32_t)demo_get_read_data());

    dram_write32(DEMO_ALLOWED_ADDR, INITIAL_ALLOWED_VALUE);
    dram_write32(DEMO_DENIED_ADDR, INITIAL_DENIED_VALUE);

    uart_puts("Step 2: program one allowed window and enable IOPMP\n");
    iopmp_program_entry(0, DEMO_ALLOWED_ADDR,
                        iopmp_make_entry_cfg(true, true, IOPMP_A_NA4));
    iopmp_enable();

    status = demo_access_read(0, DEMO_ALLOWED_ADDR, 4);
    expect_status_ok("allowed read succeeds", status);
    expect_u32("allowed read data matches DRAM",
               INITIAL_ALLOWED_VALUE, (uint32_t)demo_get_read_data());

    status = demo_access_write(0, DEMO_ALLOWED_ADDR, 4, ALLOWED_WRITE_VALUE);
    expect_status_ok("allowed write succeeds", status);
    expect_u32("allowed write updates DRAM",
               ALLOWED_WRITE_VALUE, dram_read32(DEMO_ALLOWED_ADDR));

    status = demo_access_read(0, DEMO_DENIED_ADDR, 4);
    expect_status_fail("denied read is blocked", status);
    reqinfo = iopmp_read32(IOPMP_REG_ERR_REQINFO);
    print_fault_info("read fault");
    expect_true("read fault valid bit is set",
                (reqinfo & IOPMP_ERR_REQINFO_V) != 0);
    expect_u32("read fault type is read",
               IOPMP_TTYPE_READ, iopmp_reqinfo_ttype(reqinfo));
    expect_u32("read fault reason is not-hit",
               IOPMP_ETYPE_NOT_HIT, iopmp_reqinfo_etype(reqinfo));
    expect_u32("read fault address matches denied address",
               DEMO_DENIED_ADDR, iopmp_read32(IOPMP_REG_ERR_REQADDR));
    expect_u32("read fault reqid matches RRID 0 not-hit",
               0xffff0000u, iopmp_read32(IOPMP_REG_ERR_REQID));

    iopmp_clear_fault();

    status = demo_access_write(0, DEMO_DENIED_ADDR, 4, DENIED_WRITE_VALUE);
    expect_status_fail("denied write is blocked", status);
    reqinfo = iopmp_read32(IOPMP_REG_ERR_REQINFO);
    print_fault_info("write fault");
    expect_true("write fault valid bit is set",
                (reqinfo & IOPMP_ERR_REQINFO_V) != 0);
    expect_u32("write fault type is write",
               IOPMP_TTYPE_WRITE, iopmp_reqinfo_ttype(reqinfo));
    expect_u32("write fault reason is not-hit",
               IOPMP_ETYPE_NOT_HIT, iopmp_reqinfo_etype(reqinfo));
    expect_u32("denied write leaves DRAM unchanged",
               INITIAL_DENIED_VALUE, dram_read32(DEMO_DENIED_ADDR));

    if (failures == 0) {
        uart_puts("IOPMP DEMO PASS\n");
    } else {
        uart_puts("IOPMP DEMO FAIL count=");
        uart_put_hex32(failures);
        uart_puts("\n");
    }

    for (;;) {
        __asm__ volatile("wfi");
    }
}
