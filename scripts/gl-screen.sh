#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jowi Aoun
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Runs a command on a screen of its own, with OpenGL on it.
#
#   scripts/gl-screen.sh <command> [argument...]
#
# For the pictures people look at. Qt Quick draws through the graphics card, or
# with the processor alone when there is none. The second is what a headless
# capture gets. It leaves the edge of every round thing jagged, and it draws a
# scrolled page wrong at any scale above one, so it cannot make a picture sharp
# enough for a phone's store page.
#
# The screen is sway with no monitor, as in scripts/check-layer-shell.sh. OpenGL
# is llvmpipe, the part of Mesa that draws on the processor, so this needs no
# graphics card and never uses one. Mesa is the one in flake.lock. It is about
# 850 MB, so it is fetched here the first time and is not part of `nix develop`.
# CLIMAT_MESA names another one.
#
# The command gets CLIMAT_GL_SCREEN, which is what scripts/capture-env.sh looks
# at to choose the platform.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

fail() { printf 'gl-screen: %s\n' "$1" >&2; exit 1; }

if [ "$#" -eq 0 ]; then
  echo "usage: gl-screen.sh <command> [argument...]" >&2
  exit 2
fi
command -v sway > /dev/null || fail "sway is missing. Run this inside \`nix develop\`."

mesa="${CLIMAT_MESA:-}"
if [ -z "$mesa" ]; then
  command -v nix > /dev/null || fail "nix is missing, so set CLIMAT_MESA to a Mesa with llvmpipe."
  mesa="$(nix build --no-link --print-out-paths --inputs-from "$root" nixpkgs#mesa)"
fi
vendor="$mesa/share/glvnd/egl_vendor.d/50_mesa.json"
[ -r "$vendor" ] || fail "there is no $vendor"

# In /tmp and short, because the path of a Wayland socket has 108 bytes at most.
run="$(mktemp -d /tmp/climat-gl-XXXXXX)"
trap 'rm -rf "$run"' EXIT

# Each picture has to come out the same on every machine. llvmpipe writes code
# for the processor it is on, and two processors round a colour two ways, so it
# is held to what they all have.
# Qt puts letters in its glyph cache in the order of a hash that is seeded at
# random, and a letter's edge depends on its place in there, so that is fixed too.
#
# The command goes in here and not on sway's `exec` line, because sway has its
# own idea of what a quote is.
# shellcheck disable=SC2016  # these are for the script being written
{
  echo '#!/usr/bin/env bash'
  echo 'export GALLIUM_OVERRIDE_CPU_CAPS=sse4.1 LP_NATIVE_VECTOR_WIDTH=128 LP_NUM_THREADS=2'
  echo 'export CLIMAT_GL_SCREEN=1 QT_HASH_SEED=0'
  echo 'status=0'
  printf '%q ' "$@"
  echo '>&3 2>&4 || status=$?'
  echo 'echo "$status" > "$XDG_RUNTIME_DIR/status"'
  echo 'swaymsg exit > /dev/null'
} > "$run/command.sh"

cat > "$run/config" <<CONFIG
output HEADLESS-1 mode --custom 4096x4096
default_border none
# A window is the size it asks for, and not the size of the screen.
for_window [app_id=".*"] floating enable
exec bash $run/command.sh
CONFIG

XDG_RUNTIME_DIR="$run" \
  WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman \
  __EGL_VENDOR_LIBRARY_FILENAMES="$vendor" \
  LIBGL_DRIVERS_PATH="$mesa/lib/dri" GBM_BACKENDS_PATH="$mesa/lib/gbm" \
  timeout -k 5 300 sway -c "$run/config" 3>&1 4>&2 > "$run/sway.log" 2>&1 || true

if [ ! -s "$run/status" ]; then
  tail -5 "$run/sway.log" >&2
  fail "the command did not finish."
fi
exit "$(cat "$run/status")"
