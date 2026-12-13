"""Pin the app to the one model companion image produced by the locked SDK."""
import hashlib
import struct
import sys
from pathlib import Path

image = Path(sys.argv[1]).read_bytes()
if len(image) > 960 * 1024 or len(image) < 40:
    raise SystemExit("wake model does not fit the existing model partition")
count, name, files = struct.unpack_from("<I32sI", image)
if count != 1 or name.rstrip(b"\0") != b"wn9_nihaoxiaozhi_tts" or files != 3:
    raise SystemExit("expected only the WakeNet9 Nihao Xiaozhi model")
digest = ", ".join(f"0x{x:02x}" for x in hashlib.sha256(image).digest())
Path(sys.argv[2]).write_text(
    f"#pragma once\nconstexpr size_t wake_model_size = {len(image)};\n"
    f"constexpr uint8_t wake_model_digest[]{{{digest}}};\n"
)
