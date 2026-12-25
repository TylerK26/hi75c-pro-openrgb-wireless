#!/bin/sh
# Build, test and install the plugin for the current user, and let SDK clients
# (ambient lighting) see plugin devices. OpenRGB must not be running, because it
# rewrites its settings file and has the old plugin loaded.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CONFIG="${XDG_CONFIG_HOME:-$HOME/.config}/OpenRGB"

if pgrep -x openrgb >/dev/null; then
    echo "OpenRGB is running, close it first (systemctl --user stop openrgb)" >&2
    exit 1
fi

cmake -S "$ROOT" -B "$ROOT/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$ROOT/build" -j"$(nproc)"
"$ROOT/build/hi75c-tests"

install -Dm 0755 "$ROOT/build/hi75c-pro-dongle.so" "$CONFIG/plugins/hi75c-pro-dongle.so"
echo "installed $CONFIG/plugins/hi75c-pro-dongle.so"

# OpenRGB gives a new plugin the "enabled" value of the last plugin in its list,
# so add the entry here instead of leaving it to chance.
python3 - "$CONFIG/OpenRGB.json" "$ROOT/src/metadata.json" <<'PY'
import copy, json, os, shutil, sys

path, metadata_path = sys.argv[1:]
settings = {}
if os.path.exists(path):
    with open(path) as file:
        settings = json.load(file)
before = copy.deepcopy(settings)

with open(metadata_path) as file:
    metadata = json.load(file)

settings.setdefault("Server", {})["all_controllers"] = True

plugins = settings.setdefault("Plugins", {}).setdefault("plugins", [])
entry = next((p for p in plugins if p.get("name") == metadata["Name"]), None)
if entry is None:
    entry = {"name": metadata["Name"]}
    plugins.append(entry)
entry["description"] = metadata["Description"]
entry["enabled"] = True

if settings != before:
    if os.path.exists(path) and not os.path.exists(path + ".before-hi75c"):
        shutil.copy2(path, path + ".before-hi75c")
    with open(path + ".new", "w") as file:
        json.dump(settings, file, indent=4)
    os.replace(path + ".new", path)
    print('enabled the plugin and "Serve All Controllers" in', path)
PY
