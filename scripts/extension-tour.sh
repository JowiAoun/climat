#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jowi Aoun
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Runs the GNOME Shell extension in real GNOME Shells and looks at what the tiles
# do: where they are, what a click does to them, what a crash does, what each
# setting does while it runs, and what is left when the extension is switched off.
#
#   scripts/extension-tour.sh           every version below
#   scripts/extension-tour.sh 46 51     only these
#
# Run it before the extension goes to extensions.gnome.org, and before a new
# version is added to `shell-version` in its metadata.json.
#
# Each shell runs headless in a container of its own, so nothing here touches the
# session you are sitting in. scripts/shell-probe.sh is the other way round: one
# question, asked inside your own session.
#
# It needs Docker, and a dev build made inside `nix develop`. The tiles in the
# container are that build, with the Qt it was linked to: /nix/store is lent to
# the container for it. The first run makes an image per version, about 2 GB each.
# After that a version takes about 20 seconds. `docker rmi` the
# climat-extension-tour images when you are done with them.
#
# The pictures and the logs go to build/extension-tour/<version>/. Look at
# tour.png: a tile in the right place can still look wrong.

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${CLIMAT_BUILD_DIR:-$root/build/dev}"
tour="$root/tests/shell/extension-tour"

fail() { printf 'extension-tour: %s\n' "$1" >&2; exit 1; }

# The distribution that ships each version. 45 and 47 are in none that is still
# supported.
base_of() {
  case "$1" in
    46) echo ubuntu:24.04 ;;
    48) echo debian:trixie ;;
    49) echo fedora:43 ;;
    50) echo ubuntu:26.04 ;;
    51) echo fedora:45 ;;
    *) fail "no distribution is listed for GNOME $1. There are: 46 48 49 50 51" ;;
  esac
}

versions=("$@")
[ "${#versions[@]}" -gt 0 ] || versions=(46 48 49 50 51)

command -v docker > /dev/null || fail "Docker is missing."
for binary in widgets/climat-widget daemon/climat-daemon; do
  [ -x "$build/$binary" ] || fail "$build/$binary does not exist. Build the dev preset first."
done
build="$(cd "$build" && pwd)"

# shellcheck source=scripts/qt-env.sh
source "$root/scripts/qt-env.sh"
climat_qt_env || { climat_qt_env_hint >&2; exit 1; }
case "${QT_PLUGIN_PATH:-}" in
  /nix/store/*) ;;
  *) fail "this needs the Qt from \`nix develop\`, which the container can borrow." ;;
esac

wrong=()
for version in "${versions[@]}"; do
  base="$(base_of "$version")"
  image="climat-extension-tour:$version"
  out="$root/build/extension-tour/$version"

  case "$base" in
    fedora:*) dockerfile=dnf.Dockerfile ;;
    *) dockerfile=apt.Dockerfile ;;
  esac
  docker build -q --build-arg "BASE=$base" -t "$image" -f "$tour/$dockerfile" "$tour" > /dev/null

  # Everything a last run left is replaced. The container writes here as a user
  # the host does not know.
  rm -rf "$out"
  mkdir -p "$out"
  chmod 777 "$out"
  python3 "$root/scripts/extension-pack.py" "$out/extension.zip" > /dev/null

  # The home folder is in memory. On a busy disk the weather service can take
  # ten seconds to make its database, and the disk is not what is being looked at.
  printf '\n==== GNOME %s, from %s ====\n' "$version" "$base"
  if ! timeout -k 5 150 docker run --rm --tmpfs /home/u:exec,mode=1777 \
    -v "$tour:/tour:ro" -v "$build:/climat:ro" -v /nix/store:/nix/store:ro \
    -v "$out:/out" \
    -e "QT_PLUGIN_PATH=$QT_PLUGIN_PATH" -e "QML_IMPORT_PATH=$QML_IMPORT_PATH" \
    "$image" bash /tour/container.sh 2> "$out/session.log"; then
    wrong+=("$version")
  fi
done

printf '\n'
if [ "${#wrong[@]}" -gt 0 ]; then
  fail "wrong on GNOME ${wrong[*]}. The logs are in build/extension-tour/"
fi
echo "extension-tour: ok on GNOME ${versions[*]}. Look at build/extension-tour/*/tour.png"
