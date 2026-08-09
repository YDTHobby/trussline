# V-179 mobile settings evidence

Redmi `23106RN0DA`, 1600x720, final Android debug UI.

- `graphics-three-tiers.png`: the normal phone Graphics page contains exactly LOW, MEDIUM, and HIGH, plus explanatory text. No granular override or duplicate quality selector is reachable.
- `graphics-high-selected.png`: the final measured HIGH row is detected and highlighted after a fresh launch.
- `graphics-low-selected-reload.png`: tapping LOW through the real UI immediately highlights it and exposes the one required quit/reopen action for creation/load-time budgets. The log records `Quality preset applied: LOW`.
- `audio-curated.png`: the phone Audio page exposes master volume, menu music, creak sound, and one spatial-sound switch. Doppler and individual EFX tuning remain available to desktop/diagnostic configurations but are not normal phone settings.

Gameplay, Interface, and General received the same treatment: common user choices remain; collision bypass, replay-buffer internals, raw mod paths, cache maintenance, asynchronous-physics tuning, and other expert controls are retained in CVars/desktop UI rather than deleted.
