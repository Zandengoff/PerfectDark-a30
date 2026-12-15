#!/bin/sh
# Package the A30 build into the A30PORTS layout.
#
#   sh a30/package.sh                 # ROM-free package
#   sh a30/package.sh baserom.z64     # also put your ROM in Perfect Dark/rom.z64
#
# Result: dist/a30/ (the layout) and PerfectDark-A30.zip.
set -e
cd "$(dirname "$0")/.."

ROM="${1:-}"
BIN=build/a30/pd
[ -f "$BIN" ] || { echo "ERROR: $BIN is missing; run sh a30/build.sh first" >&2; exit 1; }

DIST=dist/a30
GAME="$DIST/Perfect Dark"
rm -rf "$DIST"
mkdir -p "$GAME/data"

cp "$BIN" "$GAME/pd"
chmod 755 "$GAME/pd"
cp "a30/Perfect Dark.sh" "$DIST/Perfect Dark.sh"
chmod 755 "$DIST/Perfect Dark.sh"
cp a30/README.txt "$DIST/README.txt"
chmod 644 "$DIST/README.txt"
if [ -n "$ROM" ]; then
    [ -f "$ROM" ] || { echo "ERROR: $ROM not found" >&2; exit 1; }
    cp "$ROM" "$GAME/rom.z64"
fi

python3 - "$DIST" "PerfectDark-A30.zip" <<'PY'
import os, sys, zipfile
root, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for d, dirs, files in sorted(os.walk(root)):
        dirs.sort()
        rel = os.path.relpath(d, root)
        if rel != "." and not files and not dirs:
            info = zipfile.ZipInfo(rel + "/")
            info.external_attr = (0o40755 << 16) | 0x10
            z.writestr(info, "")
        for f in sorted(files):
            p = os.path.join(d, f)
            info = zipfile.ZipInfo.from_file(p, os.path.relpath(p, root))
            info.compress_type = zipfile.ZIP_DEFLATED
            with open(p, "rb") as fh:
                z.writestr(info, fh.read())
PY

echo
echo "=== $PWD/PerfectDark-A30.zip ==="
python3 -c "import zipfile,sys; [print('  %9d  %s' % (i.file_size, i.filename)) for i in zipfile.ZipFile(sys.argv[1]).infolist()]" PerfectDark-A30.zip
ls -lh PerfectDark-A30.zip
