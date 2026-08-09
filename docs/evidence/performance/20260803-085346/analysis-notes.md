# Analysis notes — V-123 terrain-light isolation

This 30-second Redmi capture runs the standard moving-Daf workload with
`gfx_flares_mode=All vehicles, all lights`. It verifies that the dedicated
terrain-sun mask retains the one-light shader's performance while vehicle
point lights exist. PID 12903 and SurfaceFlinger PID 991 survived the capture;
thermal status remained `none`, and the captured logs contain no fatal,
Vulkan, suboptimal-present, assertion, ANR, SIGSEGV, or SIGABRT match.

The trace contains 867 complete frame markers. Frame p50/p95 is
33.430/41.396 ms; render p50/p95 is 29.880/33.333 ms. SurfaceFlinger records
870 frames at a 34.449 ms mean interval, or 29.028 effective fps. This is
close to V-97's one-light baseline (29.961 fps, render p50 29.669 ms) and far
from V-100's rejected eight-light shader (22.337 fps, render p50 38.947 ms).
Physics sync p95 is 0.012 ms and the worker remains restricted to CPU6/7.

The separate stationary A/B in `docs/evidence/V-123-terrain-light-mask`
toggles the parking brake with every lamp source enabled. Far/mid/near terrain
luminance remains flat across all three states: 124.256/124.246/124.287,
138.532/138.553/138.602, and 126.720/126.720/126.713 respectively. Before the
fix the same trigger changed terrain by roughly 30% (V-99). The screenshots
still expose the separate white terrain-grid artifact; this result does not
claim to fix it.

Trace SHA-256:
`74436b002ae1d6cfafb3803957dacded8ab63e47e164d8f093be50c555079813`.
