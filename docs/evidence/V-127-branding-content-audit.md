# V-127 — Trussline branding and inherited-content audit

Date: 2026-08-03

## Scope

- Preserve GPL provenance, copyright headers, namespaces, compatible file/config names, upstream technical references, and explicit attribution.
- Replace fork-facing product, package, window, version, error, console, UI, integration, launcher, and profile-directory identity.
- Remove inherited upstream logo/promo/installer artwork from runtime and documentation surfaces.
- Audit inherited visual content against the rule that community mods may not be redistributed.

## Content finding

`resources/wallpapers` contained 23 loading screenshots. Its README linked the depicted terrains, vehicles, loads, and props to dozens of upstream community repository pages. Those works have individual licensing and are outside the V-88 GPLv3 starter-content closure. The entire carousel and README were removed. `GUIManager::SetUpMenuWallpaper()` now generates a 1×1 dark RGBA texture at runtime; no replacement bitmap asset was introduced.

Removed branding artwork:

- `source/main/ror.ico`
- `tools/windows/ror.ico`, `RoRSetupLarge.bmp`, `ror-64.bmp`
- `resources/icons/ror.png`
- `resources/mygui/rorlogo.png`, `rorlogo_a.png`
- `resources/OgreCore/ror-promo-02b.jpg`
- duplicate documentation logos under `doc/images`
- the obsolete Snap desktop icon under `meta/gui`

The Windows executable intentionally has no custom icon until Trussline has original artwork.

The long-tail integration audit also removed the obsolete upstream Snap recipe, replaced the Linux launcher/desktop entry/man page with Trussline-named equivalents, changed the Conan package identity to `trussline`, and removed active links to upstream-operated services. Discord presence is disabled until Trussline owns an application ID, and the AI waypoint menu now accepts local presets only instead of automatically downloading an upstream community file. Explicit upstream attribution and technical provenance remain.

## Build and artifact evidence

- Desktop MSVC/OGRE 14 target: pass; CMake target remains internally named `RoR`, output is `build-ogre14/bin/Trussline.exe`.
- Desktop executable: 13,196,800 bytes; SHA-256 `2b11728b60c6f017a91114be8f3bbffd1eb8a62e28d2e04f97079e526957335e`.
- Windows version resource: FileDescription `Trussline soft-body vehicle simulator`; ProductName `Trussline`; OriginalFilename `Trussline.exe`; CompanyName `YDTHobby`.
- Host standalone solver CTest: 21/21 passed.
- Bundled data: 127 files / 98,361,352 bytes; manifest version `56e086af42483a6aa6e50230677c002dc5e48f8099a644da082940f5c8d0e9c1`.
- Arm64 debug APK: 112,161,027 bytes; SHA-256 `36b3c67346333f4bfbc8f0d4866e038b7c7407cd9d9aff6011e84bfbc1aeb461`.
- APK: 552 entries, all unique; no `wallpapers.zip`, removed logo/promo filename, or nested loading screenshot. The intentionally removed Android `dashboards.zip`/MyGUI pack also remains absent; ordinary GPL base-content vehicle instrument resources are retained.
- Resource invalidation fix: ZIP custom commands depend on their generated file lists, so deleting a source asset forces archive recreation after reconfigure. Desktop configure also removes stale `RoR.exe`, which would otherwise be swept into Windows packaging by the installer glob.

## Redmi smoke

The final APK installed on Xiaomi 23106RN0DA (`XSPJKJYX9DR4MBYD`). A cold launch reached the main menu, continuously presented at about 30 fps, and rendered the generated dark backdrop. Log inspection found zero fatal exception, app ANR, SIGSEGV/SIGABRT, runtime assertion, Vulkan error, or missing-resource matches. The app was force-stopped and the process-death recovery marker is absent.

Screenshot: `V-127-branding-smoke.png`, SHA-256 `65aa0f708afea873ac2697d2739d3bf93d2c2c3efc16c0b66d2524435ed00879`.
