# V-124 controller camera and bounded-route evidence

Date: 2026-08-03  
Device: Xiaomi 23106RN0DA / Android 13 / arm64-v8a / USB ADB `XSPJKJYX9DR4MBYD`

## Accepted controller/camera checks

- D-pad Up reaches the new bindable `EV_CAMERA_CYCLE_VEHICLE` action rather than legacy `EV_CAMERA_CHANGE`.
- Four consecutive presses produced close chase, Daf cinecam, following bird's-eye, and standard chase. See `curated-1.png` through `curated-4.png`.
- D-pad Down queued camera reset; D-pad Left/Right queued indicators; Select visibly opened the small map (`select-map-cycle.png`); LB/RB queued shifts; R3 queued lookback. Start/pause is in `start-pause-menu.png`.
- The initial/reset chase distance no longer adds the former extra 50 percent. Right-stick axes feed the existing orbit-camera actions.

These are automated Android event/render checks. Physical-axis feel and control ergonomics are deliberately deferred until the Phase 5 human pass.

## Accepted bounded route

Preset: `android/tests/vehicle-route-RoR.cfg`  
Final APK: SHA-256 `c7d39eb2abe924867b724ebc2b22f61603c871950d823ba79920d36ca0781e9e`, 152,646,142 bytes

The diagnostic idled for two seconds before sampling `Actor::m_avg_node_position`, then supplied only ordinary production accelerate and steer-right events for 116 seconds. It never changed actor position or physics state directly. Ten-second samples stayed within 24.072 m of the settled origin while wheel speed reached approximately 5.4 m/s. The final two-second brake phase stopped at 0.002 m/s with 12.731 m final displacement. PID 17746 survived; the filtered log contained no fatal, ANR, SIGSEGV, or `VK_ERROR` match. `route-loop-mid.png` and `route-loop-end.png` show a coherent vehicle during motion and after braking.

## Rejected attempts

1. The first waypoint follower sampled the average-node position before initial physics settling. The origin was about `(1027,1026)` and the first settled sample about `(512,512)`, creating a false 725 m maximum displacement. This was diagnostic initialization, not vehicle travel. The explicit settle delay fixes it.
2. With the settled origin, the pure-pursuit follower oscillated around waypoint 3 and diverged. It was replaced with a continuous physical steering loop, which is the stable bounded workload needed for the 28-minute unattended endurance segment.

No performance, thermal, numerical-stability, or subjective-control claim is made by this two-minute functional run.
