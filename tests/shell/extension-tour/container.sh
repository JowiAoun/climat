#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jowi Aoun
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The root half of scripts/extension-tour.sh, inside the container: what a
# desktop session expects to find before it starts, and then tour.sh as an
# ordinary user.
#
#   /tour        this directory
#   /climat      the dev build, from this tree
#   /out         the extension's zip, and where the pictures and the logs go

set -euo pipefail

runtime=/tmp/runtime
mkdir -p /run/dbus "$runtime"
chown u "$runtime"
chmod 700 "$runtime"

# GNOME Shell will not start without a login manager to ask about the seat, and
# a container has none. dbusmock answers for it.
dbus-uuidgen --ensure
dbus-daemon --system --fork
python3 -m dbusmock --system --template logind > /out/logind.log 2>&1 &
sleep 1

# The names the extension looks for in PATH. The daemon answers from a recorded
# place, so the top bar has a known number in it and nothing here needs the
# network.
wrap() {
  printf '#!/bin/sh\nexec /climat/%s "$@"\n' "$2" > "/usr/local/bin/$1"
  chmod +x "/usr/local/bin/$1"
}
wrap climat-daemon 'daemon/climat-daemon --fixture toronto'

# The settings window asks this one for the list of tiles. The answer is kept,
# because nothing here can read what is written in that window.
cat > /usr/local/bin/climat-widget <<'WIDGET'
#!/bin/sh
[ "$1" = --list ] || exec /climat/widgets/climat-widget "$@"
/climat/widgets/climat-widget --list > /out/list.log
status=$?
cat /out/list.log
exit "$status"
WIDGET
chmod +x /usr/local/bin/climat-widget

su u -c "gnome-extensions install /out/extension.zip"

# XDG_RUNTIME_DIR has to be in the environment of the bus itself, and not only of
# the shell. The bus starts dconf, dconf marks a changed setting by touching a
# file in there, and a shell that looks in another folder never sees one change.
status=0
su u -c "env PATH=/usr/local/bin:\$PATH XDG_RUNTIME_DIR='$runtime' \
  LC_ALL=C.UTF-8 LIBGL_ALWAYS_SOFTWARE=1 QT_QUICK_BACKEND=software \
  QT_PLUGIN_PATH='$QT_PLUGIN_PATH' QML_IMPORT_PATH='$QML_IMPORT_PATH' \
  dbus-run-session -- bash /tour/tour.sh" || status=$?

# The host reads these as somebody else.
chmod -R a+rwX /out
exit "$status"
