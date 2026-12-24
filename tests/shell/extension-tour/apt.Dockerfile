# SPDX-FileCopyrightText: 2026 Jowi Aoun
# SPDX-License-Identifier: GPL-3.0-or-later
#
# A GNOME Shell from Debian or Ubuntu, for scripts/extension-tour.sh.
ARG BASE
FROM $BASE
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update -qq && apt-get install --no-install-recommends -y -qq gnome-shell mutter gjs dbus dbus-user-session dbus-bin libgl1-mesa-dri libegl1 libglib2.0-bin python3-dbusmock gir1.2-adw-1 procps imagemagick fonts-dejavu-core >/dev/null && rm -rf /var/lib/apt/lists/*
RUN useradd -m u
