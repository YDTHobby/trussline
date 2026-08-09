# Analysis notes — V-126 Simple2 reference-grid removal

## Result

The white square pattern was not a terrain material, texture, derived-data, or
Vulkan defect. `content/simple2-terrain/simple2.tobj` explicitly instantiated
the legacy editor object `grid 512, 0.1, 512` at the player start. The shared
loader turns that declaration into a 50 by 50 metre, one-metre-step
`Ogre::ManualObject` named `ReferenceGrid`, rendered as a line list with
`BaseWhiteNoLighting`. Removing the declaration removes the complete pattern.

This corrects the earlier V-77/V-123 diagnosis that treated the pattern as a
terrain shader or derived-data artifact. No renderer or terrain-generator code
changed.

## Isolation on the reference phone

Device: Xiaomi 23106RN0DA, Android 13, arm64-v8a, Mali-G52-class Vulkan driver,
ADB serial `XSPJKJYX9DR4MBYD`.

All trials used the same Simple2 character start and a debug-only replacement
of `files/content/simple2-terrain.zip`:

1. The untouched archive reproduced the white square pattern
   (`before-legacy-reference-grid.png`).
2. Changing the gravel layer world size from 3.3 m to 33.0 m enlarged only the
   gravel texture; the grid retained the same one-metre geometry and screen
   spacing. This rejected texture borders and DDS mip seams.
3. Disabling both layer normal and specular mapping left the grid intact. This
   rejected those shader paths.
4. Restoring all terrain options and replacing only the `grid` line with a
   comment removed every line. `after-bundled-content.png` repeats that result
   from the rebuilt self-contained APK, not the debug override.

## Regression checks

The source archive was rebuilt through the normal CMake content target. Its
logical content hash is
`73842BC1278BF93D1CBC805923EEEFC6DB7CA012F38E671F3E5FB4BD17064AF5`;
the packed ZIP SHA-256 is
`0ac7fa74fa4fdc38fe9bf192f62b46cf3acc0163c82fb41fee4c59c555c08dfd`.
The versioned base-content/material audit passes for all three reviewed GPLv3
archives and the new logical hash is pinned in
`tools/assets/audit-base-materials.ps1`.

The final debug APK is 128,832,891 bytes with SHA-256
`71a4b32f5cc63e3f4ebf83eb2e387cc5778ad79c3e9dd8349287a30612571f1f`.
Artifact inspection found 553 unique entries, zero MyGUI/dashboard matches, and
the nested Simple2 archive contains no active `grid` declaration. Its versioned
content marker on the phone is
`74cfd98d1dfc44c23d37e39361f1efd0917ffca8a0d4c8795b60babb19092a57`.

The V-123 all-light regression was repeated after vehicle load. Two logged
`KEYCODE_P` parking-brake pulses produced `light-state-0.png` through
`light-state-2.png`. Mean luminance remained:

| Terrain band | State 0 | State 1 | State 2 | Maximum spread |
|---|---:|---:|---:|---:|
| Far | 124.516 | 124.511 | 124.511 | 0.005 |
| Mid | 126.084 | 126.090 | 126.086 | 0.005 |
| Near | 126.508 | 126.514 | 126.516 | 0.008 |

The desktop OGRE 14 executable relinked under the MSVC environment, the arm64
APK build and artifact verifier passed, the bundled-content cold launch reached
the terrain, and the vehicle preset reached `DONE LOADING VEHICLE`. Neither
bounded Android log contained a fatal, `VK_ERROR`, `VK_SUBOPTIMAL_KHR`, abort,
or Android runtime crash match. Thermal status remained `none` during the final
capture.

## Evidence hashes

| File | SHA-256 |
|---|---|
| `after-bundled-content.png` | `afaf6071b7ec41d1974b18cd534afae74d8376ad53d24aa8a0d118bae8775105` |
| `light-state-0.png` | `35ce0299bdad0a0a9cd16a91bbf994c29977bdd0b414434da7c41e8996e33aaf` |
| `light-state-1.png` | `1c5c52914aa7fa11d2c36ca24bee6809729e9b601e30c36b281e414040a15c06` |
| `light-state-2.png` | `2a22c6c111c82e0b00d147a4eaf2be5f13f2d1254099533b6bade7730c237121` |

