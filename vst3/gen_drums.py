#!/usr/bin/env python3
"""Generate DrumSamplesData.h from raw 48 kHz mono float32 drum one-shots."""

import pathlib
import struct
import sys


def read_f32_le(path: pathlib.Path) -> list[float]:
    data = path.read_bytes()
    count = len(data) // 4
    return list(struct.unpack(f"<{count}f", data[: count * 4]))


def format_array(name: str, samples: list[float]) -> str:
    lines = [f"static constexpr size_t {name}Count = {len(samples)};",
             f"static const float {name}[] = {{"]
    for i in range(0, len(samples), 8):
        chunk = ", ".join(f"{v:.8e}f" for v in samples[i : i + 8])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit(f"Usage: {sys.argv[0]} <drums_dir> <output_header>")
    drums_dir = pathlib.Path(sys.argv[1])
    out_header = pathlib.Path(sys.argv[2])
    out_header.parent.mkdir(parents=True, exist_ok=True)

    kick = read_f32_le(drums_dir / "kick.raw")
    snare = read_f32_le(drums_dir / "snare.raw")
    hat = read_f32_le(drums_dir / "hat.raw")

    content = "\n".join([
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace nichelooper::drums {",
        "static constexpr int32_t kDrumSampleRate = 48000;",
        format_array("kDrumKick", kick),
        format_array("kDrumSnare", snare),
        format_array("kDrumHat", hat),
        "} // namespace nichelooper::drums",
        "",
    ])
    out_header.write_text(content, encoding="utf-8")


if __name__ == "__main__":
    main()
