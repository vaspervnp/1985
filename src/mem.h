#pragma once
#include "types.h"
#include "cartridge.h"

/* CPC memory map:
 *   0x0000-0x3FFF  lower ROM (OS) or RAM bank
 *   0x4000-0x7FFF  RAM
 *   0x8000-0xBFFF  RAM
 *   0xC000-0xFFFF  upper ROM (selected by port 0xDFxx) or RAM bank
 *
 * Upper ROM slots: 0=BASIC, 7=AMSDOS. All others return 0xFF.
 * 464: 64 KB RAM, no extra banks
 * 6128: 128 KB RAM, banked via Gate Array (modes 0-7)
 * Expansion — DK'tronics (≤576 KB): port 0x7Fxx, data bits[5:3] select bank group.
 *   bits[5:3]=0 → standard 6128 extra 64 KB (RAM banks at offset 64–128 KB)
 *   bits[5:3]=1–7 → 7 × 64 KB expansion banks (128–576 KB)
 * Expansion — Yarek 4 MB (>576 KB): OUT &7xxx,&C0+ with the port's address
 *   bits A10–A8 carrying the upper three bits of the 64 KB bank number,
 *   inverted (CPCWiki "CPC4MB": port %0111 1bbb xxxx xxxx, data %11bb bccc):
 *     bank (0–63) = ((~A10..A8) & 7) << 3 | data bits[5:3]
 *   Port 0x7Fxx = 512 KB group 0 (DK'tronics compatible), 0x7Exx = group 1,
 *   ..., 0x78xx = group 7. Bank n is stored at offset (n + 1) * 64 KB, so a
 *   CPC with the full 4 MB has 64 KB + 64 × 64 KB = 4160 KB.
 *   The group lives in ram_bank bits[8:6] (bank_high); bits[5:0] are the
 *   data bits as written. Only decoded when ram_size > 576 KB, so smaller
 *   machines keep their old behaviour.
 */
#define ROM_OS_SIZE    0x4000
#define ROM_BASIC_SIZE 0x4000
#define RAM_SIZE       0x410000  /* 4160 KB max (6128 + Yarek 4 MB); actual usable size is Mem.ram_size */
#define RAM_DKTRONICS_MAX 0x90000 /* 576 KB: above this the Yarek A10–A8 bits are decoded */
#define ROM_EXT_COUNT  32        /* expansion ROM slots 0-31 */
#define SNAPSHOT_ROM_COUNT 256   /* RASM RM00-RMFF upper-ROM chunks */

typedef struct Mem {
    u8   ram[RAM_SIZE];
    int  ram_size;              /* actual usable RAM in bytes (from config.memory_kb * 1024) */
    u8   rom_os[ROM_OS_SIZE];
    u8   rom_basic[ROM_BASIC_SIZE];
    u8   rom_amsdos[ROM_BASIC_SIZE];
    bool amsdos_present;
    /* expansion ROMs: slot 0=BASIC fallback, 7=AMSDOS fallback, 1-6/8-31 free */
    u8   rom_ext[ROM_EXT_COUNT][ROM_BASIC_SIZE];
    bool rom_ext_present[ROM_EXT_COUNT];
    /* Sparse RASM supersnapshot ROM overlays. These remain separate from
     * configured ROMs so loading a normal SNA can reveal the user's ROM
     * setup again without reinitialising the machine. */
    u8  *snapshot_lower_rom;
    u8  *snapshot_upper_rom[SNAPSHOT_ROM_COUNT];
    bool lower_rom_enabled;
    bool upper_rom_enabled;
    u8   upper_rom_select;  /* current upper ROM slot (written via port 0xDFxx) */
    u16  ram_bank;          /* banking config: bits[5:0] = MMR data bits (group<<3 | mode),
                               bits[8:6] = Yarek 512 KB group from port A10–A8 */
    /* When non-NULL and the lower ROM is enabled, reads in 0x0000-0x3FFF
     * come from this buffer instead of rom_os. Used by the M4 board's
     * C_ROMLOW (0x433D) "hack low rom" mode that FUZIX v2.0.7+ uses to
     * detect the board (reads byte 0x100, expects 'M' — start of the
     * "MV - SNA" snapshot header) and to fetch the M4 rom slot number
     * from offset 0x0. Set/cleared by m4.c's C_ROMLOW handler. */
    const u8 *lower_rom_override;
    /* Stub "M4 snapshot ROM" used by FUZIX detection. Real M4 firmware
     * exposes a full snapshot loader here; FUZIX only reads two bytes
     * (rom number at 0x0, 'M' identifier at 0x100) so a 16 KB blob with
     * just those is enough to pass detection and let FUZIX proceed to
     * use C_SDREAD/C_SDWRITE, which we already emulate. */
    u8   m4_snapshot_rom_stub[ROM_OS_SIZE];

    /* CPC Plus cartridge/ASIC memory mapping. Cartridge ROM pages are 16 KB;
     * RMR2 can map one into any lower 16 KB bank or expose ASIC registers at
     * 0x4000-0x7FFF. The register page starts as backing storage and is
     * interpreted by the ASIC implementation as support is added. */
    Cartridge cartridge;
    bool plus;
    u8   plus_lower_bank;
    u8   plus_lower_page;
    bool plus_register_page;
    u8   plus_registers[CARTRIDGE_PAGE_SIZE];
} Mem;

void mem_init(Mem *m);
int  mem_load_os(Mem *m, const char *path);            /* reload lower ROM only */
int  mem_load_rom(Mem *m, const char *os_path, const char *basic_path);
int  mem_load_cartridge(Mem *m, const char *path);
int  mem_load_amsdos(Mem *m, const char *path);        /* slot 7 default; non-fatal */
void mem_unload_amsdos(Mem *m);                        /* clear slot 7 default */
int  mem_load_rom_ext(Mem *m, int slot, const char *path);  /* expansion slot 0-31 */
void mem_unload_rom_ext(Mem *m, int slot);
int  mem_set_snapshot_rom(Mem *m, int bank, const u8 *data);
const u8 *mem_get_snapshot_rom(const Mem *m, int bank);
void mem_clear_snapshot_roms(Mem *m);
void mem_plus_reset_mapping(Mem *m);
void mem_plus_set_rmr2(Mem *m, u8 value);
void mem_plus_select_upper_rom(Mem *m, u8 value);
u32  mem_ram_offset(const Mem *m, u16 addr);
u32  mem_ram_offset_for_config(u16 ram_bank, u16 addr);
int  mem_visible_ram_bank(const Mem *m, u16 addr);
int  mem_visible_rom_bank(const Mem *m, u16 addr);
u8   mem_read(Mem *m, u16 addr);
u8   mem_read_video(const Mem *m, u16 addr); /* CRTC/GA reads RAM, bypassing ROM */
u8   mem_read_dma(Mem *m, u16 addr);     /* Plus DMA sees physical base RAM */
void mem_write(Mem *m, u16 addr, u8 val);
