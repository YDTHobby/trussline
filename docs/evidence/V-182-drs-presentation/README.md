# V-182 dynamic-resolution presentation boundary

Device: Redmi `23106RN0DA` (`XSPJKJYX9DR4MBYD`), Android 13, MIUI/BLAST, native 1600x720. This is a bounded compositor investigation, not a thermal soak or a new performance claim.

`android/tests/drs-presentation-RoR.cfg` fixes the render scale at 0.70, producing a 1120x504 Vulkan surface while retaining the LOW scene, vehicle and complete touch HUD. It separates panel composition from the adaptive controller, which correctly stays at native resolution when LOW already has enough headroom.

## Result

No SurfaceView-only variant produced a correct full-panel image on this device:

| Variant | Device result |
|---|---|
| Full-layout `SurfaceView.setScaleX/Y` | Fills the panel by scaling the already full-size view to 2286x1029; the world and right/bottom HUD are cropped. See `fixed-070.png`. |
| Repeated public `SurfaceControl.Transaction.setGeometry` | The reduced image remains 1120x504 at the top-left, with blank right/bottom regions. See `fixed-070-layer-geometry.png`. |
| GameActivity-compatible SurfaceView framework hook | Android 13 supplied the expected 1.4285715 scale, but the composed result still remained 1120x504. See `fixed-070-framework-hook.png` and its log. |
| Reduced-size transformed parent wrapper | The compositor still exposed only the 1120x504 child layer. Moving the SurfaceView above the app window did not change the result. See `fixed-070-parent-wrapper.png` and `fixed-070-above-window.png`. |

The last three variants were experiments only and were reverted. Production retains the prior implementation and all LOW/MEDIUM/HIGH configs continue to force `gfx_dynamic_resolution=false`. A future implementation must either prove a vendor-independent composition mechanism or explicitly price an engine-owned upscale target; native LOW already holds the 30 fps target, so neither is on the current critical path.

## Restoration check

The restored assetless debug APK is 38,166,980 bytes, SHA-256 `7b6b0459b5b8c6af9040129ccb1a8cc6b955b75c7a122372cff19d849a23bb0d`. With the authoritative LOW config, PID 21593 survived the twelve-second visual check, no fatal/ANR/device-lost/assertion signature matched, and `native-restored.png` shows correct 1600x720 world and HUD coverage. The phone was returned to LOW and the app was stopped.

Probe-config SHA-256: `5205b9fdbd3f87c4f7e239b85df016ca2d72bc3caa90f5e0ff870f5cae322434`.
