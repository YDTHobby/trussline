# V-129 — SkyX aborts inside the Mali driver

Captured 2026-08-03 on Redmi `23106RN0DA` (serial `XSPJKJYX9DR4MBYD`),
Android 13, arm64-v8a, Mali-G52 class, Vulkan 1.1.177.

No screenshot accompanies this note: the process aborts before presenting a
frame, so any capture would show the launcher and would misrepresent the state.

## Repro

```
powershell -File android/deploy-android.ps1 -SkipApk -SkipContent \
  -Serial XSPJKJYX9DR4MBYD -Config android/tests/skyx-smoke-RoR.cfg
adb -s XSPJKJYX9DR4MBYD shell am start -W \
  -n org.trussline.game/org.trussline.game.TrusslineActivity
```

The preset differs from `terrain-smoke-RoR.cfg` in exactly one line:
`gfx_sky_mode=SkyX (best looking, slower)`.

## Observed

The app loads normally through RTSS init and resource setup, gets as far as
loading the SkyX pack, then aborts:

```
Trussline/stdio: Installing plugin: GLSLang Program Manager
Trussline/stdio: [RoR|Gfx] RTSS initialized (target language: glslang)
Trussline/stdio: [RoR|ContentManager] Loading resource pack "SkyX" to group "SkyXRG" (ZIP archive)
libc    : stack corruption detected (-fstack-protector)
libc    : Fatal signal 6 (SIGABRT), code -1 (SI_QUEUE) in tid 12367 (Thread-28)
```

Backtrace:

```
#00 pc 000000000008ce34  /apex/com.android.runtime/lib64/bionic/libc.so (abort+164)
#01 pc 00000000000a3d44  /apex/com.android.runtime/lib64/bionic/libc.so (__stack_chk_fail+20)
#02 pc 0000000000797aec  /vendor/lib64/egl/libGLES_mali.so
#03 pc aaaaaaaa00003186  <unknown>
```

## Reading

Frame #02 is the **vendor driver**, not Trussline and not OGRE. The stack
canary is failing inside Mali's own code, so this is a driver fault triggered
by something we hand it during SkyX setup, not a bug in the ported shaders —
a bad shader would surface as an OGRE exception, not a smashed stack.

Sandstorm and Caelum-free terrain runs on the identical build are unaffected,
so the trigger is specific to what SkyX creates.

## Untested hypothesis, cheapest first

SkyX's skydome mesh declares a **1-component float texcoord** (`uv2`, carrying
per-vertex opacity). Single-component float vertex attributes are legal but
unusual, and Mali drivers have a poor record with them. Widening it to a
`vec2`/`vec4` in the vendored `SkyX::MeshManager` — and the matching `IN(...)`
in `SkyX_Skydome_vp.shader` — is a contained experiment that would confirm or
eliminate this without touching the atmosphere maths.

Second, independent check: run the same preset on any non-Mali device. That
immediately separates "SkyX is broken" from "SkyX is broken on Mali".

## Status

Caelum is **deliberately retained**. The replacement is unproven on the only
GPU in the pool, and deleting a working fallback for an unproven one would be
the wrong trade. Tracked as R-28.
