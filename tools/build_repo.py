#!/usr/bin/env python3
"""Compile every game in ports/ and write a PortMaster source into dist/.

  python3 tools/build_repo.py --base-url https://github.com/OWNER/REPO/releases/latest/download

Each ports/<name>/ becomes <name>.zip. Zips are byte-for-byte repeatable, so
PortMaster only offers an update when a game really changed.
"""
import argparse, glob, hashlib, json, os, shlex, shutil, struct, subprocess, sys, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE_PREFIX, SOURCE_NAME = "mygames", "My Games"

def run(*cmd):
    return subprocess.run(cmd, check=True, capture_output=True, text=True, cwd=ROOT).stdout

def md5(path):
    with open(path, "rb") as f:
        return hashlib.md5(f.read()).hexdigest()

def add(zf, arcname, data, executable=False):
    info = zipfile.ZipInfo(arcname, (2020, 1, 1, 0, 0, 0))
    info.compress_type = zipfile.ZIP_DEFLATED
    info.external_attr = (0o100755 if executable else 0o100644) << 16
    zf.writestr(info, data)

def read(path):
    with open(path, "rb") as f:
        return f.read()

def git_date(folder, first):
    try:
        out = run("git", "log", "--format=%cs", "--", folder).split()
    except (OSError, subprocess.CalledProcessError):
        out = []
    return (out[-1] if first else out[0]) if out else "2026-01-01"

def build_port(name, port_dir, dist, work, cc):
    meta = json.loads(read(os.path.join(port_dir, "port.json")))
    scripts = [f for f in os.listdir(port_dir) if f.endswith(".sh")]
    if len(scripts) != 1:
        sys.exit(f"{name}: needs exactly one .sh launch script")
    if meta["name"] != f"{name}.zip" or sorted(meta["items"]) != sorted([scripts[0], f"{name}/"]):
        sys.exit(f"{name}: 'name' and 'items' in port.json must match the folder and script")
    shot = read(os.path.join(port_dir, "screenshot.png"))
    if shot[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", shot[16:24]) != (640, 480):
        sys.exit(f"{name}: screenshot.png must be a 640x480 PNG")

    binary = os.path.join(work, f"{name}.aarch64")
    sources = sorted(glob.glob(os.path.join(port_dir, "src", "*.c")))
    flags = shlex.split(run("sdl2-config", "--cflags", "--libs"))
    subprocess.run(shlex.split(cc) + ["-O2", "-Wall", "-Wextra", "-s", "-Icommon",
                   *sources, "-o", binary, *flags, "-lm"], check=True, cwd=ROOT)

    zip_path = os.path.join(dist, f"{name}.zip")
    with zipfile.ZipFile(zip_path, "w") as zf:
        script = read(os.path.join(port_dir, scripts[0])).replace(b"\r\n", b"\n")
        add(zf, scripts[0], script, executable=True)
        add(zf, f"{name}/{name}.aarch64", read(binary), executable=True)
        for folder, dirs, files in os.walk(port_dir):
            dirs.sort()
            rel = os.path.relpath(folder, port_dir).replace(os.sep, "/")
            if rel == "src":
                dirs.clear()
                continue
            for f in sorted(files):
                if rel == "." and f in scripts:
                    continue
                arc = f"{name}/{f}" if rel == "." else f"{name}/{rel}/{f}"
                add(zf, arc, read(os.path.join(folder, f)))
    return meta, shot, zip_path

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--base-url", required=True)
    ap.add_argument("--cc", default=os.environ.get("CC", "cc"))
    args = ap.parse_args()
    base = args.base_url.rstrip("/")

    dist, work = os.path.join(ROOT, "dist"), os.path.join(ROOT, "build")
    for d in (dist, work):
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)

    ports, shots = {}, {}
    for port_dir in sorted(glob.glob(os.path.join(ROOT, "ports", "*"))):
        name = os.path.basename(port_dir)
        meta, shot, zip_path = build_port(name, port_dir, dist, work, args.cc)
        rel = f"ports/{name}"
        meta["source"] = {
            "url": f"{base}/{name}.zip",
            "md5": md5(zip_path),
            "size": os.path.getsize(zip_path),
            "date_added": git_date(rel, True),
            "date_updated": git_date(rel, False),
        }
        ports[f"{name}.zip"] = meta
        shots[f"{name}.screenshot.png"] = shot

    images = os.path.join(dist, "images.zip")
    with zipfile.ZipFile(images, "w") as zf:
        for arc, data in shots.items():
            add(zf, arc, data)

    catalog = {"ports": ports, "utils": {"images.zip": {
        "name": "images.zip", "url": f"{base}/images.zip",
        "md5": md5(images), "size": os.path.getsize(images)}}}
    with open(os.path.join(dist, "ports.json"), "w") as f:
        json.dump(catalog, f, indent=2)

    source = {"prefix": SOURCE_PREFIX, "api": "PortMasterV3", "name": SOURCE_NAME,
              "url": f"{base}/ports.json", "last_checked": None, "version": 3, "data": {}}
    with open(os.path.join(dist, f"030_{SOURCE_PREFIX}.source.json"), "w") as f:
        json.dump(source, f, indent=2)
    print(f"dist/: {len(ports)} game(s)")

if __name__ == "__main__":
    main()
