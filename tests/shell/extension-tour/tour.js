// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What tour.sh asks the shell. Handed to org.gnome.Shell.Eval once, and every
// answer is a string.

globalThis.tour = (() => {
    const {Clutter, GLib, Meta} = imports.gi;
    const UUID = 'climat@JowiAoun.github.io';
    let pointer = null;

    const windows = () => global.get_window_actors().map(a => a.meta_window);
    const titled = title => windows().filter(w => w.get_title() === title);
    const tiles = () => titled('Climat widgets');

    return {
        state: () => `${Main.extensionManager.lookup(UUID)?.state}`,

        // Window type 1 is DESKTOP and layer 0 is the one under everything.
        tiles: () => tiles()
            .map(w => `${w.window_type} ${w.on_all_workspaces} ${w.get_layer()}`)
            .join(', '),

        // How far the tiles are from the named edges of the work area.
        gaps: (...edges) => {
            const [w] = tiles();
            if (!w)
                return '';
            const r = w.get_frame_rect();
            const a = Main.layoutManager.getWorkAreaForMonitor(Main.layoutManager.primaryIndex);
            const gap = {
                left: r.x - a.x,
                top: r.y - a.y,
                right: a.x + a.width - r.x - r.width,
                bottom: a.y + a.height - r.y - r.height,
            };
            return edges.map(edge => gap[edge]).join(' ');
        },

        shape: () => {
            const [w] = tiles();
            if (!w)
                return '';
            const r = w.get_frame_rect();
            return r.width > r.height ? 'wide' : 'tall';
        },

        inAltTab: () => `${global.display.get_tab_list(Meta.TabList.NORMAL_ALL, null)
            .some(w => w.get_title() === 'Climat widgets')}`,

        bar: () => {
            const button = Main.panel.statusArea[UUID];
            return button ? button._label.text : 'none';
        },

        focus: () => global.display.focus_window?.get_title() ?? 'none',

        overview: () => {
            Main.overview.hide();
            return `${Main.overview.visible}`;
        },

        // Asks for a place on the screen and answers with where the window is.
        // It is there once it has drawn itself, which is later than when the
        // shell first lists it.
        place: (title, x, y, width, height) => {
            const w = titled(title).find(shown => shown.get_compositor_private()?.visible);
            if (!w)
                return 'not shown';
            const r = w.get_frame_rect();
            if (r.x !== x || r.y !== y || r.width !== width || r.height !== height)
                w.move_resize_frame(true, x, y, width, height);
            return `${r.x} ${r.y} ${r.width} ${r.height}`;
        },

        // The bottom window first.
        stack: () => global.display.sort_windows_by_stacking(windows())
            .map(w => w.get_title()).join(', '),

        // On the bottom right corner of the tiles, which nothing covers.
        clickTiles: () => {
            const seat = (global.stage.context?.get_backend?.()
                ?? Clutter.get_default_backend()).get_default_seat();
            pointer ??= seat.create_virtual_device(Clutter.InputDeviceType.POINTER_DEVICE);
            const r = tiles()[0].get_frame_rect();
            const now = () => GLib.get_monotonic_time();
            pointer.notify_absolute_motion(now(), r.x + r.width - 40, r.y + r.height - 40);
            pointer.notify_button(now(), Clutter.BUTTON_PRIMARY, Clutter.ButtonState.PRESSED);
            pointer.notify_button(now(), Clutter.BUTTON_PRIMARY, Clutter.ButtonState.RELEASED);
            return 'clicked';
        },
    };
})();
'ready'
