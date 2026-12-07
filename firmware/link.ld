/* Ollee custom app for Gregor's ST BLE_Ota bootloader.
   Loads at 0x08007000. Offset 0x140 holds a pointer to the magic word 0x94448A29,
   which is the final word of the image; the image size is a multiple of 8 (flash double-words),
   exactly like the official firmware image. RAM starts at 0x20000010 so the bootloader's
   boot-request bytes at 0x20000000..2 are never used for variables. */
MEMORY
{
  FLASH (rx) : ORIGIN = 0x08007000, LENGTH = 400K
  RAM   (rwx): ORIGIN = 0x20000010, LENGTH = 0x16FF0   /* ends at 0x20017000 */
  NOINIT (rw): ORIGIN = 0x20017000, LENGTH = 0x8FF0    /* kept across restarts (notifications, your own faces), below the run-magic word at 0x2001FFF0 */
  RAM_SHARED (rw) : ORIGIN = 0x20030000, LENGTH = 10K  /* SRAM2a: mailbox shared with the wireless core */
}
_estack = 0x20030000;
SECTIONS
{
  .isr_vector 0x08007000 :
  {
    KEEP(*(.isr_vector))
    . = 0x140;
    KEEP(*(.ota_tag_ptr))
  } > FLASH

  .text :
  {
    *(.text*) *(.rodata*)
    . = ALIGN(4);
  } > FLASH

  _sidata = LOADADDR(.data);
  .data :
  {
    . = ALIGN(4); _sdata = .;
    *(.data*)
    . = ALIGN(4); _edata = .;
  } > RAM AT > FLASH

  .bss (NOLOAD) :
  {
    . = ALIGN(4); __bss_start = .;
    *(.bss*) *(COMMON) *(BLE_DRIVER_CONTEXT) *(SYSTEM_DRIVER_CONTEXT)   /* ST transport-layer state: zeroed */
    . = ALIGN(4); __bss_end = .;
  } > RAM

  /* not cleared at start-up: the owner checks it (magic + checksum) */
  .noinit (NOLOAD) : { *(.noinit) } > NOINIT
  /* 3.8: the time tools, scores and data bank come after, so the 3.3-3.7 stores keep their places */
  .noinit2 (NOLOAD) : { *(.noinit2) } > NOINIT
  /* 3.9: the MODE order (56 ids), after the 3.8 stores */
  .noinit3 (NOLOAD) : { *(.noinit3) } > NOINIT
  /* 3.9: the chess game kept over a restart */
  .noinit4 (NOLOAD) : { *(.noinit4) } > NOINIT

  /* magic as the second word of the last 8-byte flash double-word */
  .ota_tag :
  {
    . = ALIGN(8);
    LONG(0xFFFFFFFF)
    _ota_magic = .;
    KEEP(*(.ota_tag))
  } > FLASH

  /* the wireless core finds the mailbox reference table at the start of SRAM2a */
  MAPPING_TABLE (NOLOAD) : { *(MAPPING_TABLE) } > RAM_SHARED
  MB_MEM1 (NOLOAD)       : { *(MB_MEM1) } > RAM_SHARED
  MB_MEM2 (NOLOAD)       : { _sMB_MEM2 = . ; *(MB_MEM2) ; _eMB_MEM2 = . ; } > RAM_SHARED

  /DISCARD/ : { *(.entry) }
}
