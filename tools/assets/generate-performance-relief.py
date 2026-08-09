#!/usr/bin/env python3
"""Build a deterministic, test-only non-flat terrain data root.

The terrain is original mathematical height data plus the already-audited GPLv3
Simple2 layer textures. It is not shipping content and never modifies the input
data root. The output is suitable for deploy-android.ps1 -DataRoot.
"""

from __future__ import annotations

import argparse
import binascii
import hashlib
import math
from pathlib import Path
import shutil
import struct
import zipfile
import zlib


WIDTH = 1025
HEIGHT = 1025
ARCHIVE_NAME = "trussline-performance-relief.zip"
HEAVY_ARCHIVE_NAME = "trussline-performance-heavy-relief.zip"
SHADOWED_HEAVY_ARCHIVE_NAME = "trussline-performance-shadowed-heavy-relief.zip"
PROP_GRID_ARCHIVE_NAME = "trussline-performance-prop-grid.zip"
RELIEF_TEXTURES = (
    "simple2-gravel_diffusespecular.dds",
    "simple2-gravel_normalheight.dds",
)
HEAVY_TEXTURES = RELIEF_TEXTURES + (
    "simple2-asphalt_diffusespecular.dds",
    "simple2-asphalt_normalheight.dds",
)


def png_chunk(chunk_type: bytes, payload: bytes) -> bytes:
    crc = binascii.crc32(chunk_type)
    crc = binascii.crc32(payload, crc) & 0xFFFFFFFF
    return struct.pack(">I", len(payload)) + chunk_type + payload + struct.pack(">I", crc)


def make_heightmap(width: int, height: int) -> bytes:
    rows = bytearray()
    for py in range(height):
        z = py / (height - 1) * 2.0 - 1.0
        rows.append(0)  # PNG filter: None
        for px in range(width):
            x = px / (width - 1) * 2.0 - 1.0
            radius = math.sqrt(x * x + z * z)

            # Several spatial frequencies exercise real terrain relief/LOD,
            # while a blended plateau at the authored spawn keeps the vehicle
            # benchmark repeatable instead of beginning on an arbitrary slope.
            rolling = 0.31 + 0.12 * math.sin(7.0 * x) * math.cos(5.0 * z)
            ridge = 0.10 * math.sin(15.0 * (x + z))
            hill_a = 0.25 * math.exp(-18.0 * ((x + 0.42) ** 2 + (z - 0.18) ** 2))
            hill_b = 0.20 * math.exp(-24.0 * ((x - 0.38) ** 2 + (z + 0.34) ** 2))
            relief = rolling + ridge + hill_a + hill_b

            plateau = 0.36
            blend = min(max((radius - 0.10) / 0.18, 0.0), 1.0)
            blend = blend * blend * (3.0 - 2.0 * blend)
            value = plateau * (1.0 - blend) + relief * blend
            rows.append(round(min(max(value, 0.03), 0.97) * 255.0))

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", ihdr)
        + png_chunk(b"IDAT", zlib.compress(bytes(rows), 9))
        + png_chunk(b"IEND", b"")
    )


def make_grayscale_png_8(width: int, height: int, sample) -> bytes:
    rows = bytearray()
    for py in range(height):
        rows.append(0)  # PNG filter: None
        for px in range(width):
            value = min(max(sample(px, py), 0.0), 1.0)
            rows.append(round(value * 255.0))

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", ihdr)
        + png_chunk(b"IDAT", zlib.compress(bytes(rows), 9))
        + png_chunk(b"IEND", b"")
    )


def heavy_height_value(px: int, py: int, width: int, height: int) -> float:
    x = px / (width - 1) * 2.0 - 1.0
    z = py / (height - 1) * 2.0 - 1.0
    radius = math.sqrt(x * x + z * z)

    # Smooth, deterministic multi-scale relief. The broad waves and localized
    # peaks exercise terrain LOD over a production-shaped elevation range. A
    # small central staging area keeps spawn repeatable, then blends into the
    # authored route so the vehicle reaches relief during a bounded capture.
    broad = 0.38 + 0.11 * math.sin(3.1 * x + 0.4) * math.cos(2.7 * z - 0.2)
    folded = 0.075 * (1.0 - abs(math.sin(6.5 * x + 4.2 * z)))
    detail = 0.040 * math.sin(18.0 * x - 3.0 * z) * math.cos(13.0 * z + x)
    peak_a = 0.27 * math.exp(-12.0 * ((x + 0.52) ** 2 + (z - 0.24) ** 2))
    peak_b = 0.22 * math.exp(-18.0 * ((x - 0.43) ** 2 + (z + 0.38) ** 2))
    basin = -0.12 * math.exp(-10.0 * ((x - 0.36) ** 2 + (z - 0.42) ** 2))
    relief = broad + folded + detail + peak_a + peak_b + basin

    plateau = 0.43
    blend = min(max((radius - 0.075) / 0.12, 0.0), 1.0)
    blend = blend * blend * (3.0 - 2.0 * blend)
    return min(max(plateau * (1.0 - blend) + relief * blend, 0.025), 0.975)


def make_heavy_heightmap(width: int, height: int) -> bytes:
    rows = bytearray()
    for py in range(height):
        rows.append(0)  # PNG filter: None
        for px in range(width):
            value = heavy_height_value(px, py, width, height)
            rows.extend(struct.pack(">H", round(value * 65535.0)))

    ihdr = struct.pack(">IIBBBBB", width, height, 16, 0, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", ihdr)
        + png_chunk(b"IDAT", zlib.compress(bytes(rows), 9))
        + png_chunk(b"IEND", b"")
    )


def make_heavy_blendmaps(size: int) -> dict[str, bytes]:
    def coordinates(px: int, py: int) -> tuple[float, float]:
        return (
            px / (size - 1) * 2.0 - 1.0,
            py / (size - 1) * 2.0 - 1.0,
        )

    def route(px: int, py: int) -> float:
        x, z = coordinates(px, py)
        route_z = 0.12 * math.sin(3.8 * x) - 0.08 * x
        distance = abs(z - route_z)
        return 1.0 - min(max((distance - 0.025) / 0.045, 0.0), 1.0)

    def exposed(px: int, py: int) -> float:
        x, z = coordinates(px, py)
        bands = 0.5 + 0.5 * math.sin(12.0 * x + 8.0 * z)
        ridges = abs(math.sin(5.5 * x - 7.0 * z))
        return min(max((0.58 * bands + 0.42 * ridges - 0.48) / 0.42, 0.0), 1.0)

    return {
        "trussline-heavy-route.png": make_grayscale_png_8(size, size, route),
        "trussline-heavy-exposed.png": make_grayscale_png_8(size, size, exposed),
    }


def archive_text_files() -> dict[str, bytes]:
    terrn2 = """[General]
Name = Trussline Performance Relief (diagnostic)
GeometryConfig = trussline-relief.otc
Water=0
AmbientColor = 1, 1, 1
StartPosition = 512 70 512
SandStormCubeMap = tracks/skyboxcol
Gravity = -9.81
CategoryID = 129
Version = 1
GUID = 43db9ad2-787f-4a08-92d2-30210d67c2d7

[Authors]
terrain = Trussline test generator

[Objects]
trussline-relief.tobj=
"""
    otc = """Pages_X=0
Pages_Y=0
Flat=0
HeightmapImage.0.0=trussline-relief-height.png
WorldSizeX=1024
WorldSizeZ=1024
WorldSizeY=180
PageFileFormat=trussline-relief-page-0-0.otc
LayerBlendMapSize=128
disableCaching=1
minBatchSize=17
maxBatchSize=65
LightmapEnabled=0
NormalMappingEnabled=1
SpecularMappingEnabled=1
ParallaxMappingEnabled=0
GlobalColourMapEnabled=0
ReceiveDynamicShadowsDepth=0
CompositeMapSize=1024
CompositeMapDistance=4000
SkirtSize=30
LightMapSize=1024
CastsDynamicShadows=0
MaxPixelError=5
DebugBlendMaps=0
"""
    page = """trussline-relief-height.png
1
; worldSize, diffusespecular, normalheight, blendmap, blendmapmode, alpha
3.3, simple2-gravel_diffusespecular.dds, simple2-gravel_normalheight.dds
"""
    license_note = """Trussline test-only performance relief terrain

The mathematical heightmap and terrain definitions are generated by Trussline
and distributed under GPLv3. The two Simple2 layer textures are copied from the
project's audited GPLv3 base-content archive. This diagnostic archive is not
part of the shipping content manifest.
"""
    return {
        "trussline-relief.terrn2": terrn2.encode("utf-8"),
        "trussline-relief.otc": otc.encode("utf-8"),
        "trussline-relief-page-0-0.otc": page.encode("utf-8"),
        "trussline-relief.tobj": b"// Intentionally empty diagnostic terrain.\n",
        "LICENSE.txt": license_note.encode("utf-8"),
    }


def heavy_archive_text_files() -> dict[str, bytes]:
    terrn2 = """[General]
Name = Trussline Heavy Relief (diagnostic)
GeometryConfig = trussline-heavy-relief.otc
Water=0
AmbientColor = 1, 1, 1
StartPosition = 1024 150 1024
SandStormCubeMap = tracks/skyboxcol
Gravity = -9.81
CategoryID = 129
Version = 1
GUID = dce8a413-31fb-4e98-9007-c01379379f86

[Authors]
terrain = Trussline test generator

[Objects]
trussline-heavy-relief.tobj=
"""
    otc = """PagesX=0
PagesZ=0
Flat=0
HeightmapImage.0.0=trussline-heavy-height.png
WorldSizeX=2048
WorldSizeZ=2048
WorldSizeY=320
PageFileFormat=trussline-heavy-page-0-0.otc
LayerBlendMapSize=512
disableCaching=1
minBatchSize=17
maxBatchSize=65
LightmapEnabled=0
NormalMappingEnabled=1
SpecularMappingEnabled=1
ParallaxMappingEnabled=0
GlobalColourMapEnabled=0
ReceiveDynamicShadowsDepth=0
CompositeMapSize=1024
CompositeMapDistance=4000
SkirtSize=30
LightMapSize=1024
CastsDynamicShadows=0
MaxPixelError=1
DebugBlendMaps=0
"""
    page = """trussline-heavy-height.png
3
; worldSize, diffusespecular, normalheight, blendmap, blendmapmode, alpha
3.3, simple2-gravel_diffusespecular.dds, simple2-gravel_normalheight.dds
7.5, simple2-asphalt_diffusespecular.dds, simple2-asphalt_normalheight.dds, trussline-heavy-route.png, R, 1
15.0, simple2-gravel_diffusespecular.dds, simple2-gravel_normalheight.dds, trussline-heavy-exposed.png, R, 0.70
"""
    license_note = """Trussline test-only heavy performance relief terrain

The mathematical 16-bit heightmap, blendmaps and terrain definitions are
generated by Trussline and distributed under GPLv3. The Simple2 layer textures
are copied from the project's audited GPLv3 base-content archive. This
diagnostic archive is not part of the shipping content manifest.
"""
    return {
        "trussline-heavy-relief.terrn2": terrn2.encode("utf-8"),
        "trussline-heavy-relief.otc": otc.encode("utf-8"),
        "trussline-heavy-page-0-0.otc": page.encode("utf-8"),
        "trussline-heavy-relief.tobj": b"// Intentionally empty diagnostic terrain.\n",
        "LICENSE.txt": license_note.encode("utf-8"),
    }


def shadowed_heavy_archive_text_files() -> dict[str, bytes]:
    terrn2 = """[General]
Name = Trussline Shadow-Compatible Heavy Relief (diagnostic)
GeometryConfig = trussline-shadowed-heavy-relief.otc
Water=0
AmbientColor = 1, 1, 1
StartPosition = 1024 150 1024
SandStormCubeMap = tracks/skyboxcol
Gravity = -9.81
CategoryID = 129
Version = 1
GUID = e9f8387f-d498-4c29-92fa-cb198154ec3c

[Authors]
terrain = Trussline test generator

[Objects]
trussline-shadowed-heavy-relief.tobj=
"""
    otc = """PagesX=0
PagesZ=0
Flat=0
HeightmapImage.0.0=trussline-shadowed-heavy-height.png
WorldSizeX=2048
WorldSizeZ=2048
WorldSizeY=320
PageFileFormat=trussline-shadowed-heavy-page-0-0.otc
LayerBlendMapSize=512
disableCaching=1
minBatchSize=17
maxBatchSize=65
LightmapEnabled=0
NormalMappingEnabled=1
SpecularMappingEnabled=1
ParallaxMappingEnabled=0
GlobalColourMapEnabled=0
ReceiveDynamicShadowsDepth=0
CompositeMapSize=1024
CompositeMapDistance=4000
SkirtSize=30
LightMapSize=1024
CastsDynamicShadows=0
MaxPixelError=2
DebugBlendMaps=0
"""
    page = """trussline-shadowed-heavy-height.png
2
; worldSize, diffusespecular, normalheight, blendmap, blendmapmode, alpha
3.3, simple2-gravel_diffusespecular.dds, simple2-gravel_normalheight.dds
7.5, simple2-asphalt_diffusespecular.dds, simple2-asphalt_normalheight.dds, trussline-shadowed-heavy-route.png, R, 1
"""
    license_note = """Trussline test-only shadow-compatible heavy relief terrain

The mathematical 16-bit heightmap, blendmap and terrain definitions are
generated by Trussline and distributed under GPLv3. The Simple2 layer textures
are copied from the project's audited GPLv3 base-content archive. This
diagnostic archive is not part of the shipping content manifest.
"""
    return {
        "trussline-shadowed-heavy-relief.terrn2": terrn2.encode("utf-8"),
        "trussline-shadowed-heavy-relief.otc": otc.encode("utf-8"),
        "trussline-shadowed-heavy-page-0-0.otc": page.encode("utf-8"),
        "trussline-shadowed-heavy-relief.tobj": b"// Intentionally empty diagnostic terrain.\n",
        "LICENSE.txt": license_note.encode("utf-8"),
    }


def prop_grid_archive_text_files() -> dict[str, bytes]:
    terrn2 = """[General]
Name = Trussline Prop Grid (diagnostic)
GeometryConfig = trussline-prop-grid.otc
Water=0
AmbientColor = 1, 1, 1
StartPosition = 1024 1 1024
SandStormCubeMap = tracks/skyboxcol
Gravity = -9.81
CategoryID = 129
Version = 1
GUID = d6b4eb12-785d-4ca0-a947-935e18df96a2

[Authors]
terrain = Trussline test generator

[Objects]
trussline-prop-grid.tobj=
"""
    otc = """PagesX=0
PagesZ=0
Flat=1
WorldSizeX=2048
WorldSizeZ=2048
WorldSizeY=0
PageFileFormat=trussline-prop-grid-page-0-0.otc
LayerBlendMapSize=128
disableCaching=1
minBatchSize=17
maxBatchSize=65
LightmapEnabled=0
NormalMappingEnabled=1
SpecularMappingEnabled=1
ParallaxMappingEnabled=0
GlobalColourMapEnabled=0
ReceiveDynamicShadowsDepth=0
CompositeMapSize=1024
CompositeMapDistance=4000
SkirtSize=30
LightMapSize=1024
CastsDynamicShadows=0
MaxPixelError=5
DebugBlendMaps=0
"""
    page = """trussline-prop-grid-unused-height.png
1
; worldSize, diffusespecular, normalheight, blendmap, blendmapmode, alpha
3.3, simple2-gravel_diffusespecular.dds, simple2-gravel_normalheight.dds
"""

    # 17x17 authored positions over the central 1280 m, minus a clear 180 m
    # staging circle. The ODEF is a GPL base render-only sign: no collision,
    # event, light, particle or animation work is introduced by this probe.
    tobj_lines = [
        "// Deterministic render-only prop density and distance-culling probe.",
        "set_default_rendering_distance 550",
    ]
    for grid_z, z in enumerate(range(384, 1665, 80)):
        for grid_x, x in enumerate(range(384, 1665, 80)):
            if math.hypot(x - 1024, z - 1024) < 180:
                continue
            yaw = (grid_x * 37 + grid_z * 53) % 360
            tobj_lines.append(f"{x}, 0, {z}, 0, {yaw}, 0, bigsign_empty")
    tobj = ("\n".join(tobj_lines) + "\n").encode("utf-8")

    license_note = """Trussline test-only prop-density terrain

The terrain definitions and placement grid are generated by Trussline and
distributed under GPLv3. Layer textures and the referenced render-only
bigsign_empty ODEF/mesh/material are from the project's audited GPLv3 base
resources. This diagnostic archive is not part of the shipping content
manifest.
"""
    return {
        "trussline-prop-grid.terrn2": terrn2.encode("utf-8"),
        "trussline-prop-grid.otc": otc.encode("utf-8"),
        "trussline-prop-grid-page-0-0.otc": page.encode("utf-8"),
        "trussline-prop-grid.tobj": tobj,
        "LICENSE.txt": license_note.encode("utf-8"),
    }


def add_bytes(archive: zipfile.ZipFile, name: str, payload: bytes) -> None:
    info = zipfile.ZipInfo(name, date_time=(2026, 8, 8, 0, 0, 0))
    info.compress_type = zipfile.ZIP_DEFLATED
    info.external_attr = 0o100644 << 16
    archive.writestr(info, payload)


def write_archive(
    destination: Path,
    text_files: dict[str, bytes],
    generated_files: dict[str, bytes],
    copied_textures: dict[str, bytes],
) -> None:
    with zipfile.ZipFile(destination, "w") as archive:
        for name, payload in text_files.items():
            add_bytes(archive, name, payload)
        for name, payload in generated_files.items():
            add_bytes(archive, name, payload)
        for name, payload in copied_textures.items():
            add_bytes(archive, name, payload)

    digest = hashlib.sha256(destination.read_bytes()).hexdigest()
    print(f"Generated {destination} ({destination.stat().st_size} bytes, SHA-256 {digest})")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source-root", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, required=True)
    args = parser.parse_args()

    source_root = args.source_root.resolve()
    output_root = args.output_root.resolve()
    source_content = source_root / "content" / "simple2-terrain.zip"
    source_meshes = source_root / "resources" / "meshes.zip"
    if not source_content.is_file():
        raise SystemExit(f"Missing audited Simple2 archive: {source_content}")
    if not source_meshes.is_file():
        raise SystemExit(f"Missing audited base mesh archive: {source_meshes}")
    if source_root == output_root:
        raise SystemExit("Output root must differ from the source root")

    for directory in ("resources", "content", "languages"):
        source = source_root / directory
        if source.is_dir():
            shutil.copytree(source, output_root / directory, dirs_exist_ok=True)

    destination_dir = output_root / "content"
    destination_dir.mkdir(parents=True, exist_ok=True)

    with zipfile.ZipFile(source_content, "r") as simple2:
        copied_textures = {name: simple2.read(name) for name in HEAVY_TEXTURES}
    with zipfile.ZipFile(source_meshes, "r") as meshes:
        copied_prop = {
            "bigsign_empty.odef": meshes.read("bigsign_empty.odef"),
            "bigsign.mesh": meshes.read("bigsign.mesh"),
        }

    write_archive(
        destination_dir / ARCHIVE_NAME,
        archive_text_files(),
        {"trussline-relief-height.png": make_heightmap(WIDTH, HEIGHT)},
        {name: copied_textures[name] for name in RELIEF_TEXTURES},
    )

    heavy_generated_files = {
        "trussline-heavy-height.png": make_heavy_heightmap(WIDTH, HEIGHT),
        **make_heavy_blendmaps(512),
    }
    write_archive(
        destination_dir / HEAVY_ARCHIVE_NAME,
        heavy_archive_text_files(),
        heavy_generated_files,
        copied_textures,
    )

    write_archive(
        destination_dir / SHADOWED_HEAVY_ARCHIVE_NAME,
        shadowed_heavy_archive_text_files(),
        {
            "trussline-shadowed-heavy-height.png": heavy_generated_files["trussline-heavy-height.png"],
            "trussline-shadowed-heavy-route.png": heavy_generated_files["trussline-heavy-route.png"],
        },
        copied_textures,
    )

    write_archive(
        destination_dir / PROP_GRID_ARCHIVE_NAME,
        prop_grid_archive_text_files(),
        {},
        {
            **{name: copied_textures[name] for name in RELIEF_TEXTURES},
            **copied_prop,
        },
    )

    print(f"Data root: {output_root}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
