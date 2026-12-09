# Initial game compatibility targets

This table records project targets, not claims of current playability.

| Game | Target cartridge format | Test ROM | Current status |
|---|---|---|---|
| Oink! | 4 KiB linear | User supplied; SHA-256 recorded below | ROM size verified; execution not implemented |
| Barnstorming | 4 KiB linear | Awaiting user-supplied image | Not yet tested |
| Pitfall! | 4 KiB linear | Awaiting user-supplied image | Not yet tested |
| Yars' Revenge | 4 KiB linear | Awaiting user-supplied image | Not yet tested |

## Oink! test image

- Uploaded filename: `Oink! (USA).a26`
- Size: 4,096 bytes
- SHA-256: `16c0c373238d0886c442a713f61883e1bbaf00769d190bf42c33f229c08695d6`
- The ROM itself is deliberately not committed or included in release packages.

## Validation sequence

For each title, testing must cover:
1. Confirm the exact ROM size and checksum.
2. Confirm cartridge mapping and reset vector.
3. Exercise CPU instruction coverage, including any undocumented opcodes used.
4. Verify frame timing and TIA register-write timing against Stella.
5. Verify RIOT timer, switches, and joystick behavior.
6. Verify audio output and long-session stability.
7. Mark the title playable only after real gameplay has been tested.

The four named titles are being targeted as standard 4 KiB cartridges. Actual dumps must be checked before compatibility is asserted; variants, hacks, or alternate releases may differ.
