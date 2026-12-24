# SPDX-FileCopyrightText: 2026 Jowi Aoun
# SPDX-License-Identifier: GPL-3.0-or-later
#
# A GNOME Shell from Fedora, for scripts/extension-tour.sh.
ARG BASE
FROM $BASE
RUN dnf install -y -q --setopt=install_weak_deps=False gnome-shell dbus-daemon python3-dbusmock mesa-dri-drivers mesa-libEGL procps-ng glib2 dejavu-sans-fonts ImageMagick >/dev/null && dnf clean all >/dev/null
RUN useradd -m u
