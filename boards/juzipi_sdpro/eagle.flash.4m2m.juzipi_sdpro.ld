/* SmallTV: copy of core 3.1.2 eagle.flash.4m2m.ld; only _FS_end/_SPIFFS_end changed
   (0x405FA000 -> 0x405F8000, ADR-0004, Ruling 1). Flash map (offsets):
     0x000000-0x1FFFFF  sketch + update temp area (Updater fills from right after the sketch)
     0x200000-0x3F7FFF  LittleFS, 252 blocks of 0x2000 (was 253)
     0x3F8000, 0x3F9000 settings sectors (two, alternating)
     0x3FA000           boot ledger
     0x3FB000           EEPROM (PoC settings live here, kept for rollback)
     0x3FC000-          RF cal, SDK wifi */
/* Flash Split for 4M chips */
/* sketch @0x40200000 (~1019KB) (1044464B) */
/* empty  @0x402FEFF0 (~1028KB) (1052688B) */
/* spiffs @0x40400000 (~2024KB) (2072576B) */
/* eeprom @0x405FB000 (4KB) */
/* rfcal  @0x405FC000 (4KB) */
/* wifi   @0x405FD000 (12KB) */

MEMORY
{
  dport0_0_seg :                        org = 0x3FF00000, len = 0x10
  dram0_0_seg :                         org = 0x3FFE8000, len = 0x14000
  irom0_0_seg :                         org = 0x40201010, len = 0xfeff0
}

PROVIDE ( _FS_start = 0x40400000 );
PROVIDE ( _FS_end = 0x405F8000 );
PROVIDE ( _FS_page = 0x100 );
PROVIDE ( _FS_block = 0x2000 );
PROVIDE ( _EEPROM_start = 0x405fb000 );
/* The following symbols are DEPRECATED and will be REMOVED in a future release */
PROVIDE ( _SPIFFS_start = 0x40400000 );
PROVIDE ( _SPIFFS_end = 0x405F8000 );
PROVIDE ( _SPIFFS_page = 0x100 );
PROVIDE ( _SPIFFS_block = 0x2000 );

INCLUDE "local.eagle.app.v6.common.ld"
