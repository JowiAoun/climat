<!-- SPDX-FileCopyrightText: 2026 Jowi Aoun -->
<!-- SPDX-License-Identifier: CC-BY-SA-4.0 -->

# The GNOME Shell extension

`climat@JowiAoun.github.io` puts Climat's tiles on the desktop and the current temperature in the
top bar. It is about 670 lines of GJS and **it draws no weather**.

## What it actually does

GNOME Shell cannot host a Qt Quick surface - an extension is GJS running inside gnome-shell's own
process, extensions.gnome.org forbids shipping binaries, and mutter does not implement
`wlr-layer-shell`. So the extension launches `climat-widget`, which is our own Qt process, adopts
the window that appears, types it as a desktop window and pins it below everything else.

That is the DING pattern. It was measured on GNOME Shell 46 before any of this was written, and
`docs/widgets.md` in the main repository has the verdict, the method and the four things the
measurement corrected.

```
extension  ──spawn──▶  climat-widget  ──D-Bus──▶  climat-daemon  ──HTTPS──▶  Open-Meteo
   (GJS)                  (Qt/QML)                (one fetch)
```

## It ships separately, and that is not an oversight

gnome-shell will not load an extension from inside a Flatpak: extensions live in
`~/.local/share/gnome-shell/extensions`, and the app has no `--filesystem=home` - deliberately.

So this directory is published to extensions.gnome.org on its own, with its own `shell-version`
list, and it updates on a different clock from the app. Two consequences:

- **the D-Bus interface between them is versioned.** `SchemaVersion()` is checked before anything
  else is trusted, and a mismatch shows a line of text rather than a guess drawn from a shape
  neither side understands.
- **it degrades to nothing when the app is absent.** No tiles, one line in the journal, and a
  preferences window that says why. A user who removes the Flatpak should see the widgets
  disappear, not a stack trace.

## The top bar will never look like the app

The indicator and its menu are drawn in St with the shell's own theme. They cannot use Climat's
typeface, its colour tokens or its charts, because none of that exists inside gnome-shell.

This is written down in three places - here, in `extension.js`, and in the preferences window -
because it is the first thing that looks like a bug and is not one. Making a St popup look like
Climat would mean reimplementing the design system in CSS and maintaining two of them.

## Wayland only

`Meta.WaylandClient` is what establishes that a window is ours: the shell makes a socketpair,
keeps one end, and hands the child the other as `WAYLAND_SOCKET`. `owns_window()` is then a
question about *that* `wl_client` - not about a title, and not about a sandbox id, which comes
back null for a client that connected on an inherited fd.

On X11 there is no such object. A window could be lowered but not verifiably adopted, and one the
user can raise by clicking is not a desktop widget. The extension says what it needs in the
journal and stops. GNOME has defaulted to Wayland since 3.34 and Ubuntu since 21.04.

## Installing it from this repository

```sh
ln -s "$PWD/packaging/gnome-shell/climat@JowiAoun.github.io" \
      ~/.local/share/gnome-shell/extensions/

glib-compile-schemas ~/.local/share/gnome-shell/extensions/climat@JowiAoun.github.io/schemas/

# Wayland cannot restart the shell in place, so: log out, log back in.
gnome-extensions enable climat@JowiAoun.github.io
```

For development against a build tree rather than an installed app:

```sh
CLIMAT_WIDGET=$PWD/build/dev/widgets/climat-widget gnome-extensions enable climat@JowiAoun.github.io
```

`CLIMAT_WIDGET` has to be in gnome-shell's own environment, not in your terminal's - the extension
runs inside the shell. `systemctl --user set-environment` before logging in, or use the nested
shell that `scripts/shell-probe.sh` stands up.

## What has been measured

`scripts/extension-tour.sh` runs the extension in a real GNOME Shell, headless, in a container. It
checks where the tiles sit, clicks on them with a window half over them, kills their process,
changes every setting while they run, switches the extension off and on again, and opens the
settings window. It also takes four pictures.

| GNOME | From | |
|---|---|---|
| 45, 47 | no distribution that is still supported | not run. The shells on either side of them are |
| 46 | Ubuntu 24.04 | passes |
| 48 | Debian 13 | passes |
| 49 | Fedora 43 | passes |
| 50 | Ubuntu 26.04 | passes |
| 51 | Fedora 45 | passes |

GNOME 49 changed how a window is adopted, so the extension has both ways in it and asks mutter
which one it has.

Two things a container cannot show. The lock screen needs GDM, so the tour switches the extension
off and on, which is what locking does to it. And a second monitor being unplugged has not been
tried. The Flatpak was checked on its own: it survives the spawn (`docs/widgets.md`), and it goes
when it is killed.

## Publishing it

1. Run `scripts/extension-tour.sh`, and look at the four pictures in each `tour.png`.
2. Add a new GNOME version to `shell-version` in `metadata.json` once the tour passes on it. The
   tour needs to know which distribution ships it: `base_of` in the script.
3. Run `scripts/extension-pack.py climat-gnome-extension.zip`, or take the zip from a release. They
   are the same file.
4. Upload the zip at [extensions.gnome.org/upload](https://extensions.gnome.org/upload/).

A person reviews every upload and can ask about any line in it. Their rules are the
[review guidelines](https://gjs.guide/extensions/review-guidelines/review-guidelines.html).
