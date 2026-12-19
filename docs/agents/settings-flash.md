# Settings and flash

Moved from `CLAUDE.md`, which says when to read this.

## Persistent state (flash)

- **The store** (bd o62.7.3): `src/settings/settings_store.c`'s DVTB record
  of tagged sections, every firmware's, in `NVFLASH_PAIR_SETTINGS` (3),
  written only by set-up's save (and erased by its Clear all). **Section
  tags and field keys are never reused or given another meaning**
  (`machine_tag.h`, the `BIOS_*` keys in `bios_widgets.h`). `settings_t`
  (settings.h) is the runtime view every firmware reads, filled by
  `bios_store_to_settings`; a choice list set-up's widgets share with
  `settings_fields[]` is a `SETTINGS_CHOICES_*` macro there.
- **The old records are gone** (bd o62.12.4, user 2026-12-17: a clean break
  from v0.20.3): releases up to v0.20.3 saved the terminal's DVTS, gfxtest's
  GFXT and the TRS-80's TRS8 in pairs 0-2. Nothing reads or writes them;
  such a board starts as a new one (store empty: `bios_unsaved`, set-up
  first). Pairs 0-2 stay reserved, never reused; Clear all still erases
  them, as part of its one erase over every pair (no code of their own).
  `settings_t`'s order is free now; `settings_fields[]` is indexed by it (by
  `offsetof`), filled only for set-up's fixed rows and Display's
  names). Display value 2 is never a mode (the old `display_was` none).
- Flash map (4 MB boards): image from 0 (Sock ~1.56 MB; capped at 2 MB -
  36 KB by fwupdate), staging for firmware updates 0x200000-0x3f6fff,
  settings 0x3f7000-0x3fefff (`NVFLASH_PAIR_*` in nvflash.h: a pair of
  sectors each, never moved or reused): from the top the terminal's old
  DVTS (0), gfxtest's old GFXT (1), the TRS-80's old TRS8 (2), the shared
  DVTB record (3, 0x3f7000-0x3f8fff); pairs 0-2 reserved, unused (o62.12.4).
  The last sector blank (UF2's E10 workaround
  block erases it). Larger flashes: staging at half the flash, settings
  at the top. New persistent storage comes out of the image's growth room.
- `src/platform/nvflash.c`: raw erase/program with interrupts off per
  operation (no flash_safe_execute; core 1 is in RAM); afterwards
  `rom_flash_select_xip_read_mode` back to 03h at <= 50 MHz, then quad
  EBh if a read-back matches. Callers silence the audio first
  (`audio_silence`).
- Firmware identity (`src/settings/firmware_id.h`, bd c0e.2): every image
  carries name, version, board; uf2.c finds it, set-up shows it and says
  when the file is another firmware or for another board. Never change its
  layout or rename a program. A guest's own settings: a section of the
  store (its tag in `machine_tag.h`).
- Firmware update (only set-up's Exit tab, bd o62.12.6: bios-ui's
  `w_firmware.c` over `fwflow.c`, `src/platform/fwupdate.c`):
  FIRMWARE.UF2 from the card or a stick is checked (`src/settings/uf2.c`),
  staged, CRC-verified, left on the card for the next board (user,
  2026-12-15: no FIRMWARE.OLD rename), then copied over the image
  with interrupts off for good, reading nothing from the old image.
