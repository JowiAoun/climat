// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// An ordinary window, for tour.sh to put over the tiles.

imports.gi.versions.Gtk = '4.0';
const {GLib, Gtk} = imports.gi;

Gtk.init();
const window = new Gtk.Window({title: 'ordinary', defaultWidth: 900, defaultHeight: 500});
window.set_child(new Gtk.Label({label: 'An ordinary window'}));
window.present();
new GLib.MainLoop(null, false).run();
