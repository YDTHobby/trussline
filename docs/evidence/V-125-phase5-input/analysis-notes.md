# V-125 Phase 5 Android input/UI evidence

Date: 2026-08-03  
Device: Xiaomi 23106RN0DA / Redmi 13C class, Android 13 (API 33), arm64-v8a, Mali-G52 class  
ADB serial: `XSPJKJYX9DR4MBYD`

## Scope

This evidence covers the AI-owned Phase 5 implementation and an automated touch-only functional route. It is not a substitute for the owner-directed human checks after Phase 5: physical-controller feel/reconnect, diverse machinery feel, accessibility, or the two playtest/revise cycles.

## Automated touch route

ADB touch input traversed the production screens and input path:

1. Launch and main menu.
2. Single Player and the real terrain selector.
3. Select Simple2 and enter the character state.
4. Use the touch-only `SPAWN VEHICLE` route to open the real vehicle selector.
5. Select the Daf Semi and enter it.
6. Hold the overlay's GO control; logcat reported `touch actions: 220=1.00` and the rendered truck displaced visibly.
7. Open the safe-inset command drawer, press MENU, and observe `touch actions: 173=1.00` plus the pause surface.
8. Press Exit Game. Native `main()` returned 0, GameActivity delivered `APP_CMD_TERM_WINDOW`, Home became resumed, the Activity disappeared, and the app process exited without a fatal exception or ANR.
9. Relaunch. Android assigned a fresh PID; Paddleboat initialized with result 0 and Simple2/Daf reached `TERRAIN LOADING DONE` without the OGRE singleton assertion.

The first exit implementation returned from `android_main` immediately after asking Java to finish. GameActivity's UI thread then blocked in its synchronous `onPause` native call because no worker remained to acknowledge lifecycle commands, producing a five-second focus-loss ANR. The fix keeps the native glue worker pumping until `destroyRequested`, then calls `_exit(rc)`. Process exit is intentional: the inherited engine owns process-lifetime OGRE singletons and is not re-entrant after `main()` returns.

Paddleboat also exposed a cold-start ordering rule. Calling its start path from the GameActivity worker supplied no Java Looper and crashed inside `InputManager.registerInputDeviceListener`. Initialization/start/stop now run from the Activity lifecycle on the UI thread; native polling remains mutex-protected.

## MyGUI retirement

Android configures `ROR_USE_MYGUI=OFF`, does not find or link MyGUI, and excludes `mygui.zip` plus `dashboards.zip` from the bundled data. The initial MyGUI-free launch encountered an expected stale mod-cache reference to the removed dashboard archive; the ordinary cache update removed it, after which Simple2 loaded. Desktop retains MyGUI and the final Release build linked successfully.

## Screenshots

- `trussline-phase5-controller-ui.png`: on-device controller enumeration/remapping surface.
- `trussline-phase5-text.png`: Android IME/search text-entry path.
- `trussline-phase5-mobile-settings2.png`: control, layout, quality-tier and battery-saver settings.
- `trussline-phase5-touch-selector.png`: touch-first terrain selection.
- `trussline-phase5-touch-spawn-action.png`: character-state touch-only vehicle-spawn route.
- `trussline-phase5-touch-vehicle-pick.png` and `trussline-phase5-touch-picked-truck.png`: production vehicle selector and entered Daf.
- `trussline-phase5-touch-driven-session.png`: truck after production touch driving input.
- `trussline-phase5-touch-drawer.png` and `trussline-phase5-touch-pause.png`: overflow drawer and pause/menu route.
- `trussline-phase5-nomygui-fixed.png`: in-world Android UI with MyGUI absent.
- `trussline-phase5-cold-paddleboat-fixed.png`: cold launch after UI-thread Paddleboat initialization.

No performance or control-feel claim is made by these screenshots. Those properties are unmeasured here.
