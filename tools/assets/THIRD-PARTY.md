# Asset-tool dependencies

These dependencies are host-side build tools. They are not linked into or shipped with the Trussline APK. Their outputs are data files and are not derivative binaries of the encoders.

| Dependency | Pin | License | Purpose | Source |
|---|---|---|---|---|
| Arm ASTC Encoder | 5.6.0; Windows x64 archive SHA-256 `25871b3f798005b11cfb2b369ee7911043d4d5e7bcde5b10cb8b51f81bf4a95d` | Apache-2.0 | ASTC LDR block compression | <https://github.com/ARM-software/astc-encoder/releases/tag/5.6.0> |
| Etc2Comp | commit `39422c1aa2f4889d636db5790af1d0be6ff3a226` | Apache-2.0 | ETC2 KTX1 compression and mip generation | <https://github.com/google/etc2comp> |
| lodepng (bundled by Etc2Comp) | Etc2Comp pin above | Zlib | PNG I/O for Etc2Comp | <https://github.com/lvandeve/lodepng> |
| Pillow | 11.3.0 | HPND | Source decoding and ASTC mip generation | <https://python-pillow.github.io/> |

The bootstrap script verifies the published ASTC archive hash and the exact Etc2Comp Git commit before using either tool.
