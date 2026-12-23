#!/bin/sh
set -eu

if [ $# -ne 1 ]; then
    echo "usage: $0 APP" >&2
    exit 2
fi
app=$(cd "$1" && pwd)
launcher=$app/Contents/MacOS/lom-launcher
rpath=@executable_path/../Frameworks
seconds=10

work=$(mktemp -d)
pid=
trap 'if [ -n "$pid" ]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi; rm -rf "$work"' EXIT

find "$app/Contents" -type f > "$work/files"
while read -r file; do
    file "$file" | grep -q Mach-O || continue
    otool -L "$file" | awk '$1 ~ /^@rpath\// { print $1 }' | sort -u > "$work/libraries"
    while read -r library; do
        if [ ! -e "$app/Contents/Frameworks/${library#@rpath/}" ]; then
            echo "${file#"$app"/} loads $library, which isn't in Contents/Frameworks" >&2
            exit 1
        fi
    done < "$work/libraries"
done < "$work/files"

if ! otool -l "$launcher" | awk '$1 == "cmd" { command = $2 } command == "LC_RPATH" && $1 == "path" { print $2 }' | grep -Fxq "$rpath"; then
    echo "the launcher doesn't look for its libraries in $rpath" >&2
    exit 1
fi

mkdir "$work/home"
HOME=$work/home CFFIXED_USER_HOME=$work/home "$launcher" > "$work/output" 2>&1 &
pid=$!
sleep "$seconds"
if ! kill -0 "$pid" 2>/dev/null; then
    status=0
    wait "$pid" || status=$?
    pid=
    echo "the launcher stopped within $seconds seconds, with status $status:" >&2
    cat "$work/output" >&2
    exit 1
fi
log=$(find "$work/home" -name launcher.log -type f)
if [ -z "$log" ] || ! grep -q ' starting$' "$log"; then
    echo "the launcher is running but never logged that it started:" >&2
    cat "$work/output" >&2
    exit 1
fi
echo "the launcher starts"
