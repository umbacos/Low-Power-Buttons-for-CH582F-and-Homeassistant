ENTRY(panel_loop)

/* Bound to the verified original Broadcaster from WCH EVT 2.4. */
PROVIDE(TMOS_SystemProcess = 0x20000c0a);
PROVIDE(GAPRole_SetParameter = 0x15986);

MEMORY {
    FLASH (rx) : ORIGIN = 0x1daac, LENGTH = 448K - 0x1daac
}

PHDRS {
    code PT_LOAD FLAGS(5);
}

SECTIONS {
    .text : { *(.text .text.*) *(.rodata .rodata.*) *(.srodata .srodata.*) } > FLASH :code
    /DISCARD/ : { *(.comment) *(.note*) }
}
