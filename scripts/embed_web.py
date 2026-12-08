"""Pack the production frontend into the application image."""
from pathlib import Path
from gzip import compress

Import("env")

project = Path(env.subst("$PROJECT_DIR"))
build = Path(env.subst("$BUILD_DIR"))
build.mkdir(parents=True, exist_ok=True)
target = build / "web_assets.h"
parts = ["#pragma once", "#include <pgmspace.h>"]
for name, filename in (("Index", "index.html"), ("Style", "style.css"), ("Script", "app.js")):
    data = compress((project / "web" / filename).read_bytes(), compresslevel=9, mtime=0)
    rows = [", ".join(str(byte) for byte in data[i:i + 20]) for i in range(0, len(data), 20)]
    parts.append(f"static const uint8_t Web{name}[] PROGMEM = {{\n" + ",\n".join(rows) + "\n};")
header = "\n".join(parts) + "\n"
if not target.exists() or target.read_text() != header:
    target.write_text(header)
env.Append(CPPPATH=[str(build)])
