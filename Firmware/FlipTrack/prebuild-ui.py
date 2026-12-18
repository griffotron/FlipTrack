"""PlatformIO pre-build step: turn the Svelte web UI in ./ui into C headers the firmware serves.

Runs before every firmware build, but only rebuilds the UI when something under ./ui has changed:
  1. npm install (first time only) and npm run build  -> ui/dist/index.html.gz (everything in one gzipped file)
  2. each file in ui/dist is written to include/ui/<name>_<ext>.h as a byte array
     (index.html.gz -> index_gz.h with `index_gz[]` and `index_gz_len`)

If node/npm is not installed, the existing headers in include/ui are used as they are.
"""
import hashlib
import os
import shutil

Import("env")  # noqa: F821  (provided by PlatformIO)

PROJECT = env.subst("$PROJECT_DIR")  # noqa: F821
UI_DIR = os.path.join(PROJECT, "ui")
DIST_DIR = os.path.join(UI_DIR, "dist")
HEADER_DIR = os.path.join(PROJECT, "include", "ui")
HASH_FILE = os.path.join(PROJECT, "hash.txt")
SKIP_DIRS = {"node_modules", "dist", ".vite"}


def hash_ui():
    h = hashlib.sha256()
    for root, dirs, files in os.walk(UI_DIR):
        dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS)
        for name in sorted(files):
            path = os.path.join(root, name)
            h.update(os.path.relpath(path, UI_DIR).encode())
            with open(path, "rb") as f:
                for chunk in iter(lambda: f.read(65536), b""):
                    h.update(chunk)
    return h.hexdigest()


def dump_to_header(src, dest, name):
    with open(src, "rb") as f:
        data = f.read()
    with open(dest, "w") as out:
        out.write("#pragma once\n\n#include <Arduino.h>\n\n")
        out.write(f"#define {name}_len {len(data)}\n")
        out.write(f'#define {name}_sha "{hashlib.sha256(data).hexdigest()}"\n\n')
        out.write(f"const uint8_t {name}[] = {{\n")
        for i in range(0, len(data), 16):
            out.write("    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ",\n")
        out.write("};\n")
    print(f"  {os.path.basename(dest)}: {len(data)} bytes")


def dump_dist():
    os.makedirs(HEADER_DIR, exist_ok=True)
    for old in os.listdir(HEADER_DIR):
        os.remove(os.path.join(HEADER_DIR, old))
    for file in sorted(os.listdir(DIST_DIR)):
        src = os.path.join(DIST_DIR, file)
        if not os.path.isfile(src) or not file.endswith(".gz"):   # the build also writes a brotli copy; the board serves gzip
            continue
        base, ext = os.path.splitext(file)
        name = f"{base.split('.')[0]}_{ext[1:]}"
        dump_to_header(src, os.path.join(HEADER_DIR, name + ".h"), name)


print("Running prebuild-ui.py")

current = hash_ui()
last = None
if os.path.exists(HASH_FILE):
    with open(HASH_FILE) as f:
        last = f.readline().strip()

have_headers = os.path.isdir(HEADER_DIR) and os.listdir(HEADER_DIR)

if current == last and have_headers:
    print("UI unchanged - using the existing headers in include/ui")
elif shutil.which("npm") is None:
    if have_headers:
        print("WARNING: npm not found - using the existing headers in include/ui (the UI source was not rebuilt)")
    else:
        print("ERROR: npm not found and include/ui is empty. Install Node.js (https://nodejs.org) to build the web UI.")
        env.Exit(1)  # noqa: F821
else:
    print("UI changed - building it")
    if not os.path.exists(os.path.join(UI_DIR, "node_modules")):
        if env.Execute(f'npm install --prefix "{UI_DIR}"') != 0:  # noqa: F821
            env.Exit(1)  # noqa: F821
    if env.Execute(f'npm run build --prefix "{UI_DIR}"') != 0:  # noqa: F821
        env.Exit(1)  # noqa: F821
    dump_dist()
    with open(HASH_FILE, "w") as f:
        f.write(current)

print("Completed prebuild-ui.py")
