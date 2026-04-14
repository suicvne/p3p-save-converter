# Persona 3 Portable Save Converter

This project converts Persona 3 Portable save data between the PSP/PPSSPP decrypted payload layout and the PC release `.BIN` layout.

## What the project supports today

- `PSP -> PC`
  - Accepts a PSP/PPSSPP save directory or a direct decrypted payload.
  - Prefers `P3PSAVE.BIN (decrypt).dat` when it exists.
  - Rebuilds the PC `.BIN` as:
    - the 88,500-byte PSP payload
    - plus the 3,432-byte PC-only tail
  - Restores that PC-only tail from `P3PSAVE.PCEXT` when present.
  - Falls back to a sane default of zero-filled tail data when no preserved tail exists.
- `PC -> PSP`
  - Splits a 91,932-byte PC `.BIN` into:
    - `P3PSAVE.BIN (decrypt).dat`
    - `P3PSAVE.PCEXT`
  - This preserves the PC-only tail so the save can round-trip back to PC later.
- Optional `.BINslot` copying for `PSP -> PC` output when you provide a real PC sidecar template.

## What is still not fully implemented

- Real decryption of a raw encrypted PSP `P3PSAVE.BIN`
- Real re-encryption back into a raw PSP `P3PSAVE.BIN`

That part is still blocked on the Persona 3 Portable PSP savedata encryption key and format-specific crypto implementation. The code fails clearly for that case instead of pretending the encrypted file is directly usable.

## Format model

The current converter is built around the sampled pair discussed in this repository:

- PSP decrypted payload: `88,500` bytes
- PC `.BIN`: `91,932` bytes
- PC-only trailing region: `3,432` bytes

The important design change is that the trailing `3,432` bytes are no longer treated as meaningless padding. We preserve them when converting `PC -> PSP` by writing them to `P3PSAVE.PCEXT`, and we restore them when converting `PSP -> PC`.

## Build

```sh
make
```

## Usage

### Auto-detect the direction

```sh
./p3p-save-convert --input /path/to/save --output-dir /path/to/out
```

### PSP -> PC

```sh
./p3p-save-convert \
  --input /path/to/ULES01523DATA00 \
  --output-dir /path/to/out \
  --direction psp-to-pc \
  --slot 1
```

### PC -> PSP

```sh
./p3p-save-convert \
  --input /path/to/P3PSAVE0001.BIN \
  --output-dir /path/to/out \
  --direction pc-to-psp
```

That writes:

- `P3PSAVE.BIN (decrypt).dat`
- `P3PSAVE.PCEXT`

### Reusing an existing PC `.BINslot`

```sh
./p3p-save-convert \
  --input /path/to/ULES01523DATA00 \
  --output-dir /path/to/out \
  --direction psp-to-pc \
  --slot 1 \
  --template-binslot /path/to/P3PSAVE0001.BINslot
```

## Code layout

- `src/main.c`
  - CLI parsing and usage text
- `src/p3p_converter.c`
  - Direction-aware conversion orchestration and save-layout rules
- `src/p3p_file_ops.c`
  - Shared file and path helpers

## Notes for future work

The next logical step is a dedicated crypto module that can:

1. decrypt a raw `P3PSAVE.BIN` into the 88,500-byte payload
2. encrypt that payload back into a PSP-readable raw save
3. use the correct Persona 3 Portable game key for each supported region

Once that exists, `PC -> PSP` can emit both the decrypted payload companion and the real encrypted PSP save file.
