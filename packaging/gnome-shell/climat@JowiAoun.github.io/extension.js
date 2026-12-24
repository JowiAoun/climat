// SPDX-FileCopyrightText: 2026 Jowi Aoun
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Climat's GNOME Shell extension. It draws no weather.
//
// ============================================================================
// WHAT THIS DOES, AND WHY IT CANNOT DO THE OBVIOUS THING
//
// An extension is GJS running inside gnome-shell's own process. It cannot host
// a Qt Quick surface, extensions.gnome.org forbids shipping binaries, and
// mutter still does not implement wlr-layer-shell - so there is no protocol by
// which an outside process can ask to be a desktop layer either.
//
// So a Climat widget is *our own Qt process*, and this file's whole job is to
// launch it and pin its window to the desktop. That is the DING pattern, and
// the mechanism was measured on a real shell before any of it was written:
// docs/widgets.md in the Climat repository has the numbers.
//
// Everything a user looks at is QML, which is why the tiles share components
// with the app instead of being a second implementation of the same weather.
//
// ============================================================================
// THE PANEL INDICATOR IS NOT THE APP, AND WILL NEVER LOOK LIKE IT
//
// The temperature in the top bar and the menu behind it are drawn in St with
// the shell's own theme. They cannot use Climat's typeface, its colour tokens or
// its charts, because none of that exists inside gnome-shell. This is stated
// here and in the README so that nobody files it as a bug: a St popup that
// looked like the app would mean reimplementing the design system in CSS, and
// it would drift the first time either side changed.
//
// ============================================================================
// WAYLAND ONLY, DELIBERATELY
//
// Meta.WaylandClient is what establishes that a window is ours: the shell makes
// a socketpair, keeps one end, and hands the child the other as WAYLAND_SOCKET.
// owns_window() then answers a question about *that* wl_client. On X11 there is
// no such object, the adoption cannot be verified, and a window that is merely
// lowered is one the user can raise by clicking it.
//
// GNOME has defaulted to Wayland since 3.34 and Ubuntu since 21.04. Rather than
// ship an X11 path nobody measured, the extension says what it needs and stops.

import Clutter from 'gi://Clutter';
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import GObject from 'gi://GObject';
import Meta from 'gi://Meta';
import St from 'gi://St';

import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import * as PanelMenu from 'resource:///org/gnome/shell/ui/panelMenu.js';
import * as PopupMenu from 'resource:///org/gnome/shell/ui/popupMenu.js';
import {Extension, gettext as _} from 'resource:///org/gnome/shell/extensions/extension.js';

// ---- the daemon ------------------------------------------------------------
//
// Kept in step with daemon/daemonconfig.h.in by hand, because this file ships
// from extensions.gnome.org and the app ships from Flathub - there is no build
// that sees both. The names are part of the interface contract and change only
// with the schema version below.

const DAEMON_NAME = 'io.github.JowiAoun.Climat.Daemon';
const DAEMON_PATH = '/io/github/JowiAoun/Climat/Daemon';
const DAEMON_IFACE = 'io.github.JowiAoun.Climat.Daemon1';

const APP_ID = 'io.github.JowiAoun.Climat';

// The JSON shape this file knows how to read. Deliberately a separate number
// from the daemon's: the two ship on different clocks and will routinely
// disagree by a version, and an indicator that draws a guess from a shape it
// does not understand is worse than one that says so.
const UNDERSTOOD_SCHEMA = 1;

const DAEMON_XML = `
<node>
  <interface name="${DAEMON_IFACE}">
    <method name="SchemaVersion">
      <arg type="i" direction="out"/>
    </method>
    <method name="GetSnapshot">
      <arg type="s" direction="in"/>
      <arg type="as" direction="in"/>
      <arg type="i" direction="in"/>
      <arg type="i" direction="in"/>
      <arg type="s" direction="out"/>
    </method>
    <method name="Subscribe">
      <arg type="s" direction="in"/>
      <arg type="as" direction="in"/>
      <arg type="i" direction="in"/>
      <arg type="i" direction="in"/>
      <arg type="s" direction="out"/>
    </method>
    <method name="Unsubscribe">
      <arg type="s" direction="in"/>
      <arg type="b" direction="out"/>
    </method>
    <method name="RequestRefresh">
      <arg type="s" direction="in"/>
    </method>
    <signal name="SnapshotChanged">
      <arg type="s"/>
      <arg type="s"/>
    </signal>
  </interface>
</node>`;

const DaemonProxy = Gio.DBusProxy.makeProxyWrapper(DAEMON_XML);

// What the top bar needs and nothing else. The field mask is the whole point of
// the wire format: an indicator that shows one number is not sent 408 hourly
// points.
const INDICATOR_FIELDS = [
    'place',
    'units',
    'current.temperature',
];

// ---- respawn ---------------------------------------------------------------
//
// A crashed widget host comes back, and a widget host that cannot start does
// not spin. Doubling from two seconds to a minute, reset the moment a window is
// actually adopted - so a genuine crash loop settles into one attempt a minute
// in the journal rather than several thousand.
const RESPAWN_FIRST_MS = 2000;
const RESPAWN_MAX_MS = 60000;

function log_(message) {
    console.log(`climat: ${message}`);
}

// ============================================================================
// The daemon
// ============================================================================
//
// The tiles read from climat-daemon, so something has to start it. On a .deb or
// an AppImage install that is /etc/xdg/autostart; a Flatpak has no way to put a
// file there, and the portal that would replace it - org.freedesktop.portal.
// Background - is a permission prompt the app has not been given yet.
//
// So the extension starts it when nothing else has. Cheap, idempotent and
// self-correcting: the daemon refuses to start when its name is already owned
// (exit 5), so a race between this and an autostart entry costs one process
// that exits immediately.
//
// Spawned with an ordinary Gio.Subprocess and NOT through Meta.WaylandClient.
// The daemon draws nothing, so there is no window to adopt and no reason for
// the shell to own its Wayland client - it does not have one.
class DaemonStarter {
    constructor() {
        this._watchId = 0;
        this._tried = false;
    }

    start() {
        this._watchId = Gio.bus_watch_name(
            Gio.BusType.SESSION, DAEMON_NAME, Gio.BusNameWatcherFlags.NONE,
            () => {
                // Somebody has it. Reset, so that a daemon which is upgraded
                // and does not come back gets one more attempt.
                this._tried = false;
            },
            () => this._launch());
    }

    _launch() {
        if (this._tried)
            return;
        this._tried = true;

        const dev = GLib.getenv('CLIMAT_DAEMON');
        const host = dev || GLib.find_program_in_path('climat-daemon');

        let argv;
        if (host) {
            argv = [host];
        } else if (GLib.find_program_in_path('flatpak')) {
            argv = ['flatpak', 'run', '--command=climat-daemon', APP_ID];
        } else {
            return;
        }

        try {
            Gio.Subprocess.new(argv, Gio.SubprocessFlags.NONE);
            log_('started the weather service.');
        } catch (e) {
            log_(`could not start the weather service: ${e.message}`);
        }
    }

    stop() {
        if (this._watchId !== 0) {
            Gio.bus_unwatch_name(this._watchId);
            this._watchId = 0;
        }

        // The daemon is deliberately NOT killed here. It is a shared service -
        // the app reads from it too - and an extension that stopped the weather
        // for everything else on the desktop every time the screen locked would
        // be doing something nobody asked for.
    }
}

// ============================================================================
// The widget host
// ============================================================================

class WidgetHost {
    constructor(settings) {
        this._settings = settings;
        this._client = null;
        this._proc = null;
        this._window = null;
        this._mapId = 0;
        this._monitorsId = 0;
        this._workAreasId = 0;
        this._respawnId = 0;
        this._sizeId = 0;
        this._respawnDelay = RESPAWN_FIRST_MS;
        this._stopping = false;
    }

    // The command that starts the tiles, or null when Climat is not installed.
    //
    // A host binary wins over the Flatpak: a developer with a build in their
    // PATH is testing that build. Both work - `flatpak run` execs bwrap, and
    // the inherited socket fd and WAYLAND_SOCKET both survive it, which was the
    // single riskiest assumption in this design and is the one docs/widgets.md
    // spends the most space on.
    _command() {
        const ids = this._settings.get_strv('widgets');
        if (ids.length === 0)
            return null;

        const place = this._settings.get_string('place');
        const columns = this._settings.get_int('columns');

        const args = [];
        for (const id of ids)
            args.push('--widget', id);
        if (place !== '')
            args.push('--place', place);
        args.push('--columns', `${columns}`);

        const dev = GLib.getenv('CLIMAT_WIDGET');
        if (dev)
            return [dev, ...args];

        const host = GLib.find_program_in_path('climat-widget');
        if (host)
            return [host, ...args];

        // The process we start is only the sandbox's outer half. Without
        // --die-with-parent, killing it leaves the tiles running inside.
        const flatpak = GLib.find_program_in_path('flatpak');
        if (flatpak && this._flatpakInstalled()) {
            return [flatpak, 'run', '--die-with-parent', '--command=climat-widget',
                APP_ID, ...args];
        }

        return null;
    }

    _flatpakInstalled() {
        const exports = [
            `${GLib.get_home_dir()}/.local/share/flatpak/exports/bin/${APP_ID}`,
            `/var/lib/flatpak/exports/bin/${APP_ID}`,
        ];
        return exports.some(p => GLib.file_test(p, GLib.FileTest.EXISTS));
    }

    start() {
        this._stopping = false;

        // Every tile switched off is a choice. Started with an empty list, the
        // host would put up its own default ones.
        if (this._settings.get_strv('widgets').length === 0)
            return false;

        const argv = this._command();
        if (argv === null) {
            // Once, quietly, and then never again. A user who has the extension
            // enabled and the app uninstalled is a normal state - they removed
            // the Flatpak - and it must not produce a notification storm or a
            // stack trace in their journal.
            log_('the Climat app is not installed, so there are no widgets to show.');
            return false;
        }

        // NONE, so the child inherits gnome-shell's own stdout and stderr and
        // whatever it says lands in the journal beside the shell's own lines.
        // Silencing it would make a widget host that dies on startup
        // indistinguishable from one that started and drew nothing, which is
        // the exact failure this is most likely to have.
        const launcher = new Gio.SubprocessLauncher({
            flags: Gio.SubprocessFlags.NONE,
        });

        // connect_after, so mutter has finished its own placement before we
        // move the window. Connecting to `map` itself gets a window whose frame
        // rect is not yet what it will be.
        this._mapId = global.window_manager.connect_after('map', (_wm, actor) => {
            this._onMap(actor.get_meta_window());
        });

        try {
            this._spawn(launcher, argv);
        } catch (e) {
            log_(`could not launch the widget host: ${e.message}`);
            this._teardownClient();
            this._scheduleRespawn();
            return false;
        } finally {
            // The launcher holds our copy of the child's end of the socket.
            // Until it is closed the shell cannot see the child go, and the
            // tiles of a dead process stay on the desktop.
            launcher.close();
        }

        // Of this process and no other. A restart kills one host and starts the
        // next in the same turn, and the first one's exit arrives after that:
        // acting on it threw away the window that had just been adopted.
        const proc = this._proc;
        proc.wait_async(null, () => {
            if (this._stopping || this._proc !== proc)
                return;
            log_('the widget host exited; restarting.');
            this._forgetWindow();
            this._teardownClient();
            this._scheduleRespawn();
        });

        // The work area moves without the monitors changing: a dock that starts
        // to hide itself, a panel moved to the other edge.
        this._monitorsId = Main.layoutManager.connect('monitors-changed', () => this._place());
        this._workAreasId = global.display.connect('workareas-changed', () => this._place());

        return true;
    }

    // GNOME 49 makes the client and starts the process in one call. Before it
    // the client came first, and in some shells that call took no context.
    // Which one this shell has is asked of mutter and not of a version number.
    _spawn(launcher, argv) {
        if (Meta.WaylandClient.new_subprocess) {
            this._client = Meta.WaylandClient.new_subprocess(global.context, launcher, argv);
            this._proc = this._client.get_subprocess();
            return;
        }

        try {
            this._client = Meta.WaylandClient.new(global.context, launcher);
        } catch (_e) {
            this._client = Meta.WaylandClient.new(launcher);
        }
        this._proc = this._client.spawnv(global.display, argv);
    }

    // A DESKTOP window rather than DING's title-flag hack, which predates the
    // API. It is on every workspace, out of the overview, and under every other
    // window for good. A DOCK is the first two and not the third: on Wayland it
    // shares a layer with ordinary windows, so one click on a tile brought all
    // of them up over the work.
    //
    // Hidden from the window list as well, which is alt-tab and not the user.
    //
    // GNOME 49 asks both of the window. Before it they were asked of the client.
    _adopt(w) {
        if (w.set_type) {
            w.set_type(Meta.WindowType.DESKTOP);
            w.hide_from_window_list();
        } else {
            this._client.make_desktop(w);
            this._client.hide_from_window_list(w);
        }
    }

    _onMap(w) {
        if (this._client === null || this._window !== null)
            return;

        // owns_window() is the question, and it is a question about the
        // wl_client rather than about anything visible. Matching on a window
        // title or a sandboxed app id would be guessing - and the sandbox id
        // comes back null for a client that connected on an inherited fd, which
        // is measured in docs/widgets.md and is a reasonable-looking idea that
        // does not work.
        let ours = false;
        try {
            ours = this._client.owns_window(w);
        } catch (_e) {
            ours = false;
        }
        if (!ours)
            return;

        this._window = w;
        this._respawnDelay = RESPAWN_FIRST_MS;

        try {
            this._adopt(w);
        } catch (e) {
            log_(`could not pin the tiles to the desktop: ${e.message}`);
        }

        this._place();

        // A window keeps its top left corner when it changes size, so tiles in
        // any other corner have to be put back there.
        this._sizeId = w.connect('size-changed', () => this._place());
    }

    // Where the tiles sit. An anchor plus an offset rather than absolute
    // coordinates, so that unplugging a monitor does not leave the tiles off
    // the edge of the one that is left.
    reposition() {
        this._place();
    }

    _place() {
        const w = this._window;
        if (w === null)
            return;

        // The monitor less the top bar and any dock that keeps its space, so a
        // margin is measured from what the reader sees as the edge.
        const index = Main.layoutManager.primaryIndex;
        if (index < 0)
            return;
        const area = Main.layoutManager.getWorkAreaForMonitor(index);

        const rect = w.get_frame_rect();
        const margin = this._settings.get_int('margin');
        const anchor = this._settings.get_string('anchor');

        const right = anchor.endsWith('-right');
        const bottom = anchor.startsWith('bottom-');

        const x = right
            ? area.x + area.width - rect.width - margin
            : area.x + margin;
        const y = bottom
            ? area.y + area.height - rect.height - margin
            : area.y + margin;

        w.move_frame(false, Math.round(x), Math.round(y));
        w.lower();
    }

    _scheduleRespawn() {
        if (this._stopping || this._respawnId !== 0)
            return;

        const delay = this._respawnDelay;
        this._respawnDelay = Math.min(this._respawnDelay * 2, RESPAWN_MAX_MS);

        this._respawnId = GLib.timeout_add(GLib.PRIORITY_DEFAULT, delay, () => {
            this._respawnId = 0;
            if (!this._stopping)
                this.start();
            return GLib.SOURCE_REMOVE;
        });
    }

    // Called when settings change: the tile list, the place, the column count.
    // A restart rather than a message, because the host reads all three at
    // startup and there is no interface for changing them afterwards - which is
    // the right trade for something a user touches twice a year.
    restart() {
        this.stop();
        this.start();
    }

    _forgetWindow() {
        if (this._sizeId !== 0) {
            try {
                this._window.disconnect(this._sizeId);
            } catch (_e) {
                // The window is already gone; nothing to disconnect from.
            }
            this._sizeId = 0;
        }
        this._window = null;
    }

    _teardownClient() {
        if (this._mapId !== 0) {
            global.window_manager.disconnect(this._mapId);
            this._mapId = 0;
        }
        if (this._monitorsId !== 0) {
            Main.layoutManager.disconnect(this._monitorsId);
            this._monitorsId = 0;
        }
        if (this._workAreasId !== 0) {
            global.display.disconnect(this._workAreasId);
            this._workAreasId = 0;
        }
        this._client = null;
        this._proc = null;
    }

    // Everything, and it has to be everything: the shell disables extensions on
    // the lock screen, and a widget host left running would draw the weather
    // over a locked session.
    stop() {
        this._stopping = true;

        if (this._respawnId !== 0) {
            GLib.source_remove(this._respawnId);
            this._respawnId = 0;
        }
        if (this._proc !== null) {
            try {
                this._proc.force_exit();
            } catch (_e) {
                // Already dead.
            }
        }

        this._forgetWindow();
        this._teardownClient();
        this._respawnDelay = RESPAWN_FIRST_MS;
    }
}

// ============================================================================
// The panel indicator
// ============================================================================

const ClimatIndicator = GObject.registerClass(
class ClimatIndicator extends PanelMenu.Button {
    _init(settings) {
        super._init(0.5, 'Climat');

        this._settings = settings;
        this._proxy = null;
        this._token = '';
        this._signalId = 0;
        this._watchId = 0;
        this._gone = false;

        this._label = new St.Label({
            text: '\u2014',
            yAlign: Clutter.ActorAlign.CENTER,
            styleClass: 'climat-indicator-label',
        });
        this.add_child(this._label);

        this._place = new PopupMenu.PopupMenuItem(_('Climat'), {reactive: false});
        this.menu.addMenuItem(this._place);

        this._status = new PopupMenu.PopupMenuItem('', {reactive: false});
        this.menu.addMenuItem(this._status);

        this.menu.addMenuItem(new PopupMenu.PopupSeparatorMenuItem());

        const refresh = new PopupMenu.PopupMenuItem(_('Refresh now'));
        refresh.connect('activate', () => this._refresh());
        this.menu.addMenuItem(refresh);

        const open = new PopupMenu.PopupMenuItem(_('Open Climat'));
        open.connect('activate', () => this._openApp());
        this.menu.addMenuItem(open);

        this._connect();
    }

    // Watched rather than called once. The daemon is an ordinary process that
    // can be upgraded, killed or started after the shell - and when it goes
    // away the last reading stays on screen rather than blanking, because a
    // stale number with nothing claiming it is current is more use than a dash.
    _connect() {
        this._watchId = Gio.bus_watch_name(
            Gio.BusType.SESSION, DAEMON_NAME, Gio.BusNameWatcherFlags.NONE,
            () => this._onAppeared(),
            () => this._onVanished());
    }

    _onAppeared() {
        // With a callback, so that a daemon slow to answer does not hold up the
        // whole shell while it does.
        new DaemonProxy(Gio.DBus.session, DAEMON_NAME, DAEMON_PATH, (proxy, error) => {
            if (this._gone)
                return;
            if (error) {
                log_(`could not reach the daemon: ${error.message}`);
                return;
            }
            this._proxy = proxy;
            this._handshake();
        });
    }

    _handshake() {
        this._proxy.SchemaVersionRemote((result, error) => {
            if (this._gone || this._proxy === null)
                return;
            if (error) {
                log_(`SchemaVersion failed: ${error.message}`);
                return;
            }
            const [version] = result;
            if (version !== UNDERSTOOD_SCHEMA) {
                this._status.label.text =
                    _('This extension and the Climat app are different versions.');
                this._label.text = '⚠';
                return;
            }
            this._subscribe();
        });
    }

    _subscribe() {
        const place = this._settings.get_string('place');

        this._proxy.SubscribeRemote(place, INDICATOR_FIELDS, 0, 0, (result, error) => {
            if (this._gone || this._proxy === null)
                return;
            if (error) {
                log_(`Subscribe failed: ${error.message}`);
                return;
            }
            const [token] = result;
            if (!token) {
                this._status.label.text = _('No place yet. Open Climat and choose one.');
                return;
            }
            this._token = token;

            // Filtered on the token here rather than by a bus match rule,
            // because GJS's proxy wrapper does not expose arg0 matching. It
            // costs one wakeup per other subscriber, which for a single
            // indicator is nothing; the widget host, which has one subscription
            // per tile, does add the match rule.
            this._signalId = this._proxy.connectSignal(
                'SnapshotChanged', (_p, _sender, [token_, json]) => {
                    if (token_ === this._token)
                        this._render(json);
                });

            // Asked for once, now that anything sent after it will be heard. The
            // daemon sends the next one when it next fetches, which can be five
            // minutes away.
            this._proxy.GetSnapshotRemote(place, INDICATOR_FIELDS, 0, 0, (first, failed) => {
                if (!this._gone && !failed && first[0])
                    this._render(first[0]);
            });
        });
    }

    // The place in the settings changed: let go of the old one and ask again.
    resubscribe() {
        this._unsubscribe();
        if (this._proxy !== null)
            this._subscribe();
    }

    _unsubscribe() {
        if (this._proxy === null || this._token === '')
            return;
        this._proxy.disconnectSignal(this._signalId);
        this._signalId = 0;
        this._proxy.UnsubscribeRemote(this._token, () => {});
        this._token = '';
    }

    _onVanished() {
        this._token = '';
        this._proxy = null;
        this._signalId = 0;
        this._status.label.text = _('Climat is not running.');
    }

    _render(json) {
        let snapshot;
        try {
            snapshot = JSON.parse(json);
        } catch (e) {
            log_(`a snapshot did not parse: ${e.message}`);
            return;
        }

        const current = snapshot.current || {};

        // null is not zero, and it is not "0 °C" either. The wire keeps absent
        // distinguishable all the way here and the indicator has to respect it:
        // showing 0° for a place with no reading is a temperature nobody
        // measured, in the top bar, all day.
        //
        // The number is always Celsius on the wire. `units` says what the reader
        // has the app set to; an older daemon does not send it.
        if (typeof current.temperature === 'number') {
            const fahrenheit = (snapshot.units || {}).temperature === 'fahrenheit';
            const degrees = Math.round(fahrenheit
                ? current.temperature * 9 / 5 + 32
                : current.temperature);
            this._label.text = `${degrees < 0 ? '\u2212' : ''}${Math.abs(degrees)}°`;
        } else {
            this._label.text = '\u2014';
        }

        const place = snapshot.place || {};
        this._place.label.text = place.name || _('Climat');

        if (snapshot.state === 'live')
            this._status.label.text = _('Up to date');
        else if (snapshot.state === 'cached')
            this._status.label.text = _('Showing the last reading');
        else
            this._status.label.text = _('No reading yet');
    }

    _refresh() {
        if (this._proxy === null)
            return;
        this._proxy.RequestRefreshRemote(this._settings.get_string('place'), () => {});
    }

    _openApp() {
        const app = Gio.DesktopAppInfo.new(`${APP_ID}.desktop`);
        if (app === null) {
            log_('no desktop entry for the Climat app.');
            return;
        }
        app.launch([], global.create_app_launch_context(0, -1));
    }

    destroy() {
        // Set first: every call in flight checks it before touching a label
        // that is about to be gone.
        this._gone = true;
        this._unsubscribe();
        if (this._watchId !== 0) {
            Gio.bus_unwatch_name(this._watchId);
            this._watchId = 0;
        }
        this._proxy = null;
        super.destroy();
    }
});

// ============================================================================

export default class ClimatExtension extends Extension {
    enable() {
        this._settings = this.getSettings();

        // Not there in a shell that has dropped X11, where the answer is always
        // yes.
        if (Meta.is_wayland_compositor?.() === false) {
            // Not an error dialog and not a notification. The shell is working;
            // this extension simply cannot do its job on this session type, and
            // the honest place to say so is the journal and the preferences
            // window.
            log_('this extension needs a Wayland session. See the README.');
            return;
        }

        // Started before the host, so that the first tiles find something to
        // read from rather than a skeleton and a retry.
        this._daemon = new DaemonStarter();
        this._daemon.start();

        this._host = new WidgetHost(this._settings);
        this._host.start();

        this._syncIndicator();

        // The tile list, the place and the column count are read by the host at
        // startup, so a change to any of them is a restart of it.
        this._changedIds = ['widgets', 'place', 'columns'].map(key =>
            this._settings.connect(`changed::${key}`, () => this._host.restart()));

        this._changedIds.push(
            this._settings.connect('changed::show-indicator', () => this._syncIndicator()),
            this._settings.connect('changed::place', () => this._indicator?.resubscribe()),
            this._settings.connect('changed::anchor', () => this._host.reposition()),
            this._settings.connect('changed::margin', () => this._host.reposition()));
    }

    _syncIndicator() {
        const wanted = this._settings.get_boolean('show-indicator');
        if (wanted && !this._indicator) {
            this._indicator = new ClimatIndicator(this._settings);
            Main.panel.addToStatusArea(this.uuid, this._indicator);
        } else if (!wanted && this._indicator) {
            this._indicator.destroy();
            this._indicator = null;
        }
    }

    disable() {
        for (const id of this._changedIds ?? [])
            this._settings.disconnect(id);
        this._changedIds = [];

        this._indicator?.destroy();
        this._indicator = null;

        this._host?.stop();
        this._host = null;

        this._daemon?.stop();
        this._daemon = null;

        this._settings = null;
    }
}
