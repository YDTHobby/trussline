#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later

"""Build deterministic ASTC and ETC2 KTX1 texture trees with full mip chains."""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

from PIL import Image


KTX1_IDENTIFIER = bytes.fromhex("AB4B5458203131BB0D0A1A0A")
ASTC_MAGIC = bytes.fromhex("13ABA15C")
ASTC_GL_FORMATS = {
    "4x4": 0x93B0,
    "5x4": 0x93B1,
    "5x5": 0x93B2,
    "6x5": 0x93B3,
    "6x6": 0x93B4,
    "8x5": 0x93B5,
    "8x6": 0x93B6,
    "8x8": 0x93B7,
    "10x5": 0x93B8,
    "10x6": 0x93B9,
    "10x8": 0x93BA,
    "10x10": 0x93BB,
    "12x10": 0x93BC,
    "12x12": 0x93BD,
}
INPUT_EXTENSIONS = {".png", ".jpg", ".jpeg", ".tga", ".bmp", ".dds"}


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def locate_tool(root: Path, name: str) -> Path:
    matches = sorted(root.rglob(name))
    if not matches:
        raise FileNotFoundError(f"{name} was not found under {root}; run bootstrap-texture-tools.ps1")
    return matches[0]


def renormalize_rgb(image: Image.Image) -> Image.Image:
    pixels = []
    for red, green, blue, alpha in image.getdata():
        x = red / 127.5 - 1.0
        y = green / 127.5 - 1.0
        z = blue / 127.5 - 1.0
        length = math.sqrt(x * x + y * y + z * z)
        if length > 1e-8:
            x, y, z = x / length, y / length, z / length
        pixels.append((round((x + 1.0) * 127.5), round((y + 1.0) * 127.5), round((z + 1.0) * 127.5), alpha))
    result = Image.new("RGBA", image.size)
    result.putdata(pixels)
    return result


def build_mips(source: Image.Image, normal_map: bool) -> list[Image.Image]:
    levels = [source.convert("RGBA")]
    while levels[-1].width > 1 or levels[-1].height > 1:
        previous = levels[-1]
        level = previous.resize((max(1, previous.width // 2), max(1, previous.height // 2)), Image.Resampling.LANCZOS)
        if normal_map:
            level = renormalize_rgb(level)
        levels.append(level)
    return levels


def read_astc_payload(path: Path, expected_size: tuple[int, int], block: str) -> bytes:
    data = path.read_bytes()
    if len(data) < 16 or data[:4] != ASTC_MAGIC:
        raise ValueError(f"Invalid ASTC output: {path}")
    block_x, block_y, block_z = data[4], data[5], data[6]
    width = int.from_bytes(data[7:10], "little")
    height = int.from_bytes(data[10:13], "little")
    depth = int.from_bytes(data[13:16], "little")
    expected_block = tuple(int(value) for value in block.split("x"))
    if (block_x, block_y) != expected_block or block_z != 1:
        raise ValueError(f"Unexpected ASTC block dimensions in {path}: {block_x}x{block_y}x{block_z}")
    if (width, height, depth) != (*expected_size, 1):
        raise ValueError(f"Unexpected ASTC image dimensions in {path}: {width}x{height}x{depth}")
    return data[16:]


def write_compressed_ktx(path: Path, width: int, height: int, internal_format: int, payloads: list[bytes]) -> None:
    header = KTX1_IDENTIFIER + struct.pack(
        "<13I",
        0x04030201,
        0,
        1,
        0,
        internal_format,
        0x1908,
        width,
        height,
        0,
        0,
        1,
        len(payloads),
        0,
    )
    with path.open("wb") as stream:
        stream.write(header)
        for payload in payloads:
            stream.write(struct.pack("<I", len(payload)))
            stream.write(payload)
            stream.write(b"\0" * ((-len(payload)) % 4))


def read_single_ktx_payload(path: Path, expected_size: tuple[int, int], expected_format: int) -> bytes:
    validate_ktx1(path, expected_size, 1, expected_format)
    data = path.read_bytes()
    fields = struct.unpack("<13I", data[12:64])
    key_bytes = fields[12]
    offset = 64 + key_bytes
    image_size = struct.unpack("<I", data[offset:offset + 4])[0]
    return data[offset + 4:offset + 4 + image_size]


def validate_ktx1(path: Path, expected_size: tuple[int, int], expected_mips: int, expected_format: int) -> None:
    data = path.read_bytes()
    if len(data) < 64 or data[:12] != KTX1_IDENTIFIER:
        raise ValueError(f"Invalid KTX1 output: {path}")
    fields = struct.unpack("<13I", data[12:64])
    endianness, _, _, _, internal_format, _, width, height, depth, arrays, faces, mips, key_bytes = fields
    if endianness != 0x04030201:
        raise ValueError(f"Unsupported KTX endianness in {path}")
    if (width, height) != expected_size or depth != 0 or arrays != 0 or faces != 1:
        raise ValueError(f"Unexpected KTX dimensions/type in {path}")
    if mips != expected_mips or internal_format != expected_format:
        raise ValueError(f"Unexpected KTX format/mip count in {path}: format={internal_format:#x}, mips={mips}")
    offset = 64 + key_bytes
    for _ in range(mips):
        if offset + 4 > len(data):
            raise ValueError(f"Truncated KTX mip header in {path}")
        image_size = struct.unpack("<I", data[offset:offset + 4])[0]
        offset += 4 + image_size
        offset += (-image_size) % 4
        if offset > len(data):
            raise ValueError(f"Truncated KTX mip payload in {path}")
    if offset != len(data):
        raise ValueError(f"Unexpected trailing bytes in {path}")


def run(command: list[str]) -> None:
    subprocess.run(command, check=True)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--tools", type=Path, default=Path(__file__).resolve().parents[1] / ".cache" / "texture-tools")
    parser.add_argument("--astc-block", choices=sorted(ASTC_GL_FORMATS), default="6x6")
    parser.add_argument("--astc-quality", choices=("fastest", "fast", "medium", "thorough", "verythorough", "exhaustive"), default="medium")
    parser.add_argument("--etc-effort", type=int, choices=range(0, 101), default=60, metavar="0..100")
    parser.add_argument("--normal-pattern", default=r"(?i)(normal|nrm)")
    parser.add_argument(
        "--include-pattern",
        help="optional regular expression applied to each source-relative path",
    )
    parser.add_argument(
        "--resume",
        action="store_true",
        help="validate and reuse complete output pairs already present in the output tree",
    )
    args = parser.parse_args()

    input_path = args.input.resolve()
    output_root = args.output.resolve()
    input_root = input_path if input_path.is_dir() else input_path.parent
    if output_root == input_root or input_root in output_root.parents:
        raise ValueError("output must be outside the input tree")

    include_pattern = re.compile(args.include_pattern) if args.include_pattern else None
    candidates = [input_path] if input_path.is_file() else input_path.rglob("*")
    sources = sorted(
        path
        for path in candidates
        if path.suffix.lower() in INPUT_EXTENSIONS
        and (
            include_pattern is None
            or include_pattern.search(
                (path.relative_to(input_root) if input_path.is_dir() else Path(path.name)).as_posix()
            )
        )
    )
    if not sources:
        raise ValueError(f"no supported textures found under {input_path}")

    tools_root = args.tools.resolve()
    astcenc = locate_tool(tools_root, "astcenc-sse2.exe")
    etc_tool = locate_tool(tools_root, "EtcTool.exe")
    tools_manifest_path = tools_root / "texture-tools.json"
    if not tools_manifest_path.is_file():
        raise FileNotFoundError(f"missing bootstrap manifest: {tools_manifest_path}")
    tools_manifest = json.loads(tools_manifest_path.read_text(encoding="utf-8-sig"))
    normal_pattern = re.compile(args.normal_pattern)
    manifest_assets = []

    output_paths = [
        (source.relative_to(input_root) if input_path.is_dir() else Path(source.name)).with_suffix(".ktx").as_posix().lower()
        for source in sources
    ]
    if len(output_paths) != len(set(output_paths)):
        raise ValueError("multiple source textures map to the same case-insensitive .ktx output path")

    for source in sources:
        relative = source.relative_to(input_root) if input_path.is_dir() else Path(source.name)
        relative_ktx = relative.with_suffix(".ktx")
        astc_output = output_root / "astc" / relative_ktx
        etc_output = output_root / "etc2" / relative_ktx
        astc_output.parent.mkdir(parents=True, exist_ok=True)
        etc_output.parent.mkdir(parents=True, exist_ok=True)
        normal_map = bool(normal_pattern.search(relative.as_posix()))

        with Image.open(source) as opened:
            levels = build_mips(opened, normal_map)
        has_alpha = any(alpha != 255 for alpha in levels[0].getchannel("A").getdata())

        etc_internal_format = 0x9278 if has_alpha else 0x9274
        if args.resume and astc_output.is_file() and etc_output.is_file():
            validate_ktx1(astc_output, levels[0].size, len(levels), ASTC_GL_FORMATS[args.astc_block])
            validate_ktx1(etc_output, levels[0].size, len(levels), etc_internal_format)
            manifest_assets.append({
                "path": relative.as_posix(),
                "normal_map": normal_map,
                "dimensions": [levels[0].width, levels[0].height],
                "mip_levels": len(levels),
                "source_sha256": sha256(source),
                "astc": {"path": astc_output.relative_to(output_root).as_posix(), "sha256": sha256(astc_output), "bytes": astc_output.stat().st_size},
                "etc2": {"path": etc_output.relative_to(output_root).as_posix(), "sha256": sha256(etc_output), "bytes": etc_output.stat().st_size},
            })
            continue

        with tempfile.TemporaryDirectory(prefix="trussline-texture-") as temporary:
            temp = Path(temporary)
            payloads = []
            for index, level in enumerate(levels):
                mip_png = temp / f"mip-{index}.png"
                mip_astc = temp / f"mip-{index}.astc"
                level.save(mip_png)
                run([str(astcenc), "-cl", str(mip_png), str(mip_astc), args.astc_block, f"-{args.astc_quality}", "-j", "1", "-silent"])
                payloads.append(read_astc_payload(mip_astc, level.size, args.astc_block))

            staged_astc = temp / "texture.astc.ktx"
            write_compressed_ktx(staged_astc, levels[0].width, levels[0].height, ASTC_GL_FORMATS[args.astc_block], payloads)
            validate_ktx1(staged_astc, levels[0].size, len(levels), ASTC_GL_FORMATS[args.astc_block])
            shutil.copyfile(staged_astc, astc_output)

            staged_etc = temp / "texture.etc2.ktx"
            etc_format = "RGBA8" if has_alpha else "RGB8"
            etc_payloads = []
            for index, level in enumerate(levels):
                mip_png = temp / f"mip-{index}.png"
                mip_etc = temp / f"mip-{index}.etc2.ktx"
                run([
                    str(etc_tool), str(mip_png),
                    "-format", etc_format,
                    "-effort", str(args.etc_effort),
                    "-jobs", "1",
                    "-mipmaps", "1",
                    "-output", str(mip_etc),
                ])
                etc_payloads.append(read_single_ktx_payload(mip_etc, level.size, etc_internal_format))
            write_compressed_ktx(staged_etc, levels[0].width, levels[0].height, etc_internal_format, etc_payloads)
            validate_ktx1(staged_etc, levels[0].size, len(levels), etc_internal_format)
            shutil.copyfile(staged_etc, etc_output)

        manifest_assets.append({
            "path": relative.as_posix(),
            "normal_map": normal_map,
            "dimensions": [levels[0].width, levels[0].height],
            "mip_levels": len(levels),
            "source_sha256": sha256(source),
            "astc": {"path": astc_output.relative_to(output_root).as_posix(), "sha256": sha256(astc_output), "bytes": astc_output.stat().st_size},
            "etc2": {"path": etc_output.relative_to(output_root).as_posix(), "sha256": sha256(etc_output), "bytes": etc_output.stat().st_size},
        })

    manifest = {
        "schema": 1,
        "tools": {
            "astcenc": tools_manifest["astcenc"]["version"],
            "etc2comp": tools_manifest["etc2comp"]["commit"],
            "pillow": Image.__version__,
        },
        "settings": {"astc_block": args.astc_block, "astc_quality": args.astc_quality, "etc_effort": args.etc_effort, "encoder_threads": 1},
        "assets": manifest_assets,
    }
    (output_root / "texture-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Converted {len(manifest_assets)} texture(s) with complete mip chains: {output_root}")


if __name__ == "__main__":
    main()
