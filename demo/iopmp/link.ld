ENTRY(_start)

MEMORY
{
    ram (rwx) : ORIGIN = 0x80200000, LENGTH = 128K
}

SECTIONS
{
    . = ORIGIN(ram);

    .text : ALIGN(16)
    {
        *(.text.init)
        *(.text*)
    } > ram

    .rodata : ALIGN(16)
    {
        *(.rodata*)
    } > ram

    .data : ALIGN(16)
    {
        *(.data*)
    } > ram

    .bss (NOLOAD) : ALIGN(16)
    {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        __bss_end = .;
    } > ram

    .stack (NOLOAD) : ALIGN(16)
    {
        . += 16K;
        _stack_top = .;
    } > ram
}
