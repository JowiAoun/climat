#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jowi Aoun
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Golden images: capture, compare, and re-record.
#
#   scripts/golden.sh check              compare against tests/golden/images
#   scripts/golden.sh accept             re-record them, deliberately
#   scripts/golden.sh capture <dir>      write them somewhere and stop
#
# CLIMAT_BUILD_DIR selects the build to photograph; it defaults to build/dev.
# CLIMAT_GOLDEN_FILTER=<substring> narrows the run while working on one case.
#
# CLIMAT_GOLDEN_JOBS=<n> is how many are drawn at once; it defaults to 4, or to
# the number of processors when there are fewer.
#
# ---- every case starts from nothing -----------------------------------------
#
# Each case gets a config, data and cache directory of its own. A capture writes
# its place as home and saves its window, so in a shared directory each picture
# would depend on which cases ran before it. Apart, they can be drawn side by
# side, and one case drawn alone is the same picture as in a full run.
#
# ---- how this is reproducible on a machine that is not yours ----------------
#
# Not a container, which is what docs/07 and the original plan assumed. This
# repository has something stronger already: flake.nix pins nixpkgs by revision
# in flake.lock, so `nix develop` produces the same Qt, the same FreeType and
# the same fontconfig everywhere, down to the store hash. A `debian:trixie`
# tag is a moving target by comparison - the image behind it is rebuilt, and
# `trixie` in six months is not `trixie` today.
#
# So the rule is: run this under `nix develop`. CI does. If you run it outside
# one, tst_environment will tell you the text is rasterising differently before
# any image is compared, which is the failure this is designed to produce
# instead of thirty picture diffs.
#
# The other half is FONTCONFIG_FILE, exported below. It replaces the host's
# fontconfig outright with tests/golden/fontconfig.conf, which declares no font
# directories at all - so no host font can be substituted - and pins hinting and
# antialiasing, which is where the same face on two machines otherwise lands
# glyphs at different subpixel offsets. Measured: the identical scene under
# host, pinned and empty fontconfig produced three different checksums.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/.." && pwd)"

cases_file="$root/tests/golden/cases"
images_dir="$root/tests/golden/images"
build_dir="${CLIMAT_BUILD_DIR:-$root/build/dev}"
filter="${CLIMAT_GOLDEN_FILTER:-}"

command="${1:-check}"
shift || true

case "$command" in
    check|accept) target="" ;;
    capture)
        target="${1:-}"
        if [[ -z "$target" ]]; then
            echo "golden: capture needs an output directory" >&2
            exit 2
        fi
        ;;
    -h|--help)
        sed -n '5,12p' "${BASH_SOURCE[0]}" | sed 's/^# \?//'
        exit 0
        ;;
    *)
        echo "golden: unknown command \"$command\" - check, accept or capture" >&2
        exit 2
        ;;
esac

app="$build_dir/app/climat"
gallery="$build_dir/gallery/climat-gallery"

for binary in "$app" "$gallery"; do
    if [[ ! -x "$binary" ]]; then
        echo "golden: $binary is not there. Build first, or set CLIMAT_BUILD_DIR." >&2
        exit 2
    fi
done

# The pinned capture environment, which scripts/shots.sh and
# scripts/play-shots.sh pin identically because they all read it out of the same
# file. scripts/grab.sh carries the long argument for each line.
# shellcheck source=scripts/capture-env.sh
. "$here/capture-env.sh"

# shellcheck source=scripts/qt-env.sh
. "$here/qt-env.sh" >/dev/null

scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT

# ---- and the clock, pinned in the same spirit --------------------------------
#
# The reference images are 12-hour, and they have to be pinned to something
# rather than inherited: `Settings::clockFormat` now defaults to the reader's
# own locale - a French desktop writes 15:30 - while every capture runs under
# LC_ALL=C.UTF-8, whose short format is 24-hour. Left to the default, the
# pictures would be a picture of the C locale rather than of the product, and
# they would change the day anybody touched the locale pin above.
#
# Written into the scratch config rather than passed as a flag, because that is
# where the app already looks and it needs no code to know about captures. The
# same rule the colour scheme follows in Main.qml, one preference over: a
# capture pins what it photographs.
# Both binaries, because both are photographed and they keep separate
# preference files: `climat` and `climat-gallery` share an organisation and not an
# application name, so a pin written for one leaves the other reading its
# default. That is exactly how this was found - the seven gallery cards
# carrying a time moved while every app image held still.
#
# climat-widget needs no line of its own: it deliberately answers to the app's
# application name so that a tile prints the units and the clock the reader
# chose, which is the whole of docs/widgets.md's preferences section.
out="${target:-$scratch/images}"
mkdir -p "$out"

# Draws one case into $out, and says why on stderr when it cannot.
capture_case() {
    local name="$1" executable="$2" size="$3" args="$4"
    local home="$scratch/$name" binary

    # Never the developer's own settings: a remembered window size would change
    # a capture, and a capture must not leave one behind.
    export XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache"
    mkdir -p "$XDG_CONFIG_HOME/Climat"
    for binary in climat climat-gallery; do
        printf '[time]\nformat=12h\n' > "$XDG_CONFIG_HOME/Climat/$binary.ini"
    done

    # The arguments column is a list, and quoted values in it - "Feels like" -
    # have a space in them, so it is split by eval and not by IFS.
    eval "set -- $args"

    if ! "$executable" --size "$size" "$@" --grab "$out/$name.png" >/dev/null 2>"$home/err"; then
        { echo "golden: $name failed to render"; sed 's/^/  /' "$home/err"; } >&2
        return 1
    fi

    # A capture that renders but warns is a capture of a broken scene. The QML
    # suite asserts this too, on components; here it covers the assembled page.
    if grep -qiE 'warning|error|undefined|TypeError' "$home/err"; then
        { echo "golden: $name rendered with diagnostics"; sed 's/^/  /' "$home/err"; } >&2
        return 1
    fi
}

processors="$(nproc 2>/dev/null || echo 1)"
jobs="${CLIMAT_GOLDEN_JOBS:-$((processors < 4 ? processors : 4))}"
captured=0
failed=0

while IFS='|' read -r name binary size args; do
    [[ -z "${name// }" || "${name:0:1}" == "#" ]] && continue
    if [[ -n "$filter" && "$name" != *"$filter"* ]]; then
        continue
    fi

    case "$binary" in
        app)     executable="$app" ;;
        gallery) executable="$gallery" ;;
        *)
            echo "golden: case \"$name\" names binary \"$binary\", which is not app or gallery" >&2
            exit 2
            ;;
    esac

    while [[ "$(jobs -rp | wc -l)" -ge "$jobs" ]]; do
        wait -n || failed=1
    done
    capture_case "$name" "$executable" "$size" "$args" &
    captured=$((captured + 1))
done < "$cases_file"

while [[ -n "$(jobs -p)" ]]; do
    wait -n || failed=1
done
[[ $failed -eq 0 ]] || exit 1

if [[ $captured -eq 0 ]]; then
    echo "golden: no cases matched${filter:+ filter \"$filter\"}" >&2
    exit 2
fi

if [[ "$command" == "capture" ]]; then
    echo "golden: wrote $captured image(s) to $out"
    exit 0
fi

if [[ "$command" == "accept" ]]; then
    mkdir -p "$images_dir"
    cp "$out"/*.png "$images_dir/"
    echo "golden: re-recorded $captured image(s) in tests/golden/images"
    echo "golden: the pull request has to say what changed in them and why."
    exit 0
fi

# ---- check ------------------------------------------------------------------
status=0
missing=()
differing=()

for image in "$out"/*.png; do
    name="$(basename "$image")"
    expected="$images_dir/$name"

    if [[ ! -f "$expected" ]]; then
        missing+=("$name")
        status=1
        continue
    fi

    if ! cmp -s "$image" "$expected"; then
        differing+=("$name")
        # Kept, next to the recorded one, so the failure can be looked at
        # rather than only read about.
        cp "$image" "$images_dir/$name.actual.png"
        status=1
    fi
done

if [[ ${#missing[@]} -gt 0 ]]; then
    echo "golden: no recorded image for: ${missing[*]}" >&2
    echo "golden: run scripts/golden.sh accept if these cases are new." >&2
fi

if [[ ${#differing[@]} -gt 0 ]]; then
    echo "golden: ${#differing[@]} image(s) differ: ${differing[*]}" >&2
    echo "golden: the rendering next to each is written as <name>.png.actual.png." >&2
    echo "golden: if tst_environment also failed, the machine changed and not the app -" >&2
    echo "golden: re-record rather than reading the diffs." >&2
fi

if [[ $status -eq 0 ]]; then
    echo "golden: ok - $captured image(s) match"
fi

exit $status
