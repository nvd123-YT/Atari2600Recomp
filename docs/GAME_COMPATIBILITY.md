# Initial game compatibility targets

This table records project targets and available test-image information. It does not claim that any commercial title is currently certified playable.

| Game | Target cartridge format | Test ROM | Current status |
|---|---|---|---|
| Oink! | 4 KiB linear | User-supplied; SHA-256 recorded below | Test image identified; full native gameplay is not certified |
| Barnstorming | 4 KiB linear | Awaiting user-supplied image | Not yet tested |
| Pitfall! | 4 KiB linear | Awaiting user-supplied image | Not yet tested |
| Yars' Revenge | 4 KiB linear | Awaiting user-supplied image | Not yet tested |

## Oink! test image

- Uploaded filename: Oink! (USA).a26
- Size: 4,096 bytes
- SHA-256: 16c0c373238d0886c442a713f61883e1bbaf00769d190bf42c33f229c08695d6
- The ROM itself is deliberately not committed or included in release packages.

The workbench reference runtime, static analysis, native code generator, and project exporter are implemented. This record does not assert that this particular image completes a sustained native gameplay session.

## Validation sequence

For each title, testing must cover:

1. Confirm the exact ROM size and checksum.
2. Confirm cartridge mapping and reset vector.
3. Exercise CPU instruction coverage, including any undocumented opcodes used.
4. Verify frame timing and TIA register-write timing against Stella or trusted hardware traces.
5. Verify RIOT timer, console switches, and the expected joystick/paddle controller behavior.
6. Verify audio output, reset behavior, and long-session stability in the exported native executable.
7. Mark the title playable only after real gameplay has been tested with repeatable results.

The four named titles in the table remain 4 KiB test targets. The loader additionally recognizes raw F8 (8 KiB, two 4 KiB banks) and F6 (16 KiB, four 4 KiB banks) cartridges. Mapper support is size-based for these standard formats; other bank-switch families such as 3F, E0, and FA are not supported. Actual dumps must be checked before compatibility is asserted; variants, hacks, or alternate releases may differ.