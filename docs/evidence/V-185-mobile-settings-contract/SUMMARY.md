# V-185 — mobile settings contract

Date: 2026-08-08

Device: Xiaomi 23106RN0DA / Redmi 13C class, Android 13, 1600x720

Configuration: canonical LOW, SHA-256 `2c4159970f90992bcca3563d855c50561ffec4a67bfcea40f7f4e966000266cb`

## Contract

The normal Android GAME rail contains exactly six sections: Controls, Graphics, Audio, Gameplay, Interface and General. The settings inside the five non-control sections are:

| Section | Phone-facing choices | Desktop CVar controls in the corresponding body |
|---|---:|---:|
| Graphics | 1 high-level selector: LOW / MEDIUM / HIGH | 23 |
| Audio | 4 | 15 |
| Gameplay | 7 | 12 |
| Interface | 5 | 9 |
| General | 3 | 7 |

`python tools/verification/verify_mobile_settings.py` source-audits those exact sets, rejects a second quality selector, checks the GAME rail order, and verifies representative hidden controls remain in their desktop bodies. Result: **PASS**. Android CI now runs the verifier before building dependencies.

Advanced behaviour was not deleted. Audio device/Doppler/individual EFX controls, replay buffer internals, collision bypasses, UI preset/dashboard internals, language/country scanning, mod paths, cache maintenance and async-physics policy remain in desktop, configuration or diagnostic paths. The Android surface keeps the choices a phone player is expected to change.

## Device verification

- `gameplay.png` shows the complete seven-control Gameplay surface in two unclipped cards.
- `interface.png` shows the complete five-control Interface surface in two unclipped cards.
- `general.png` shows the complete three-control General surface in two unclipped cards.
- The rail was scrolled and each section was selected by touch through the production UI.
- PID `25903` survived all navigation; the targeted fault scan found zero fatal, ANR, signal, assertion or Vulkan-device-loss matches.
- No values were changed. The private device config hash still matched canonical LOW after capture, and the app was force-stopped afterward.
- Existing V-179 captures remain the runtime evidence for the LOW/MEDIUM/HIGH Graphics surface and the four-control Audio surface.

Screenshot SHA-256:

```text
381b56e97cc1e7a6d6bd7b6e350e0d2a23cd0eeaa5d2bb64573bbe0046528bdb  gameplay.png
d7da2b7b4bd9265c0e4c5b7b103980f899f2fe23ec5d92a094c611e48ba8337c  interface.png
305e54cee1e7623049f6770f39660c2af76975da11801b38c493a51e56124a9a  general.png
```

This is a focused UI verification, not a performance or thermal soak.
