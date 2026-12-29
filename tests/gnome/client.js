// 3.0.0: the GNOME extension's D-Bus client (gnome-extension/lib/backend.js)
// and its generated logic module, with gjs, against the build's aqtruncatd on
// a private bus with activation. Usage: gjs -m client.js EXTENSION_DIR FLAG
// (while the file FLAG exists, activating the backend fails).

import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import System from 'system';

const [extension, flag] = System.programArgs;
const {BackendClient} = await import(`file://${extension}/lib/backend.js`);
const Logic = await import(`file://${extension}/lib/logic.js`);

let failures = 0;
function check(what, ok) {
    print(`${ok ? 'PASS' : 'FAIL'}: ${what}`);
    failures += ok ? 0 : 1;
}
const sleep = ms => new Promise(resolve => GLib.timeout_add(GLib.PRIORITY_DEFAULT, ms, () => {
    resolve();
    return GLib.SOURCE_REMOVE;
}));
async function until(condition, ms = 5000) {
    const end = GLib.get_monotonic_time() + ms * 1000;
    while (!condition() && GLib.get_monotonic_time() < end)
        await sleep(20);
    return condition();
}
async function terminate(pidOf) {
    const [pid] = Gio.DBus.session.call_sync('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus',
        'GetConnectionUnixProcessID', new GLib.Variant('(s)', [pidOf]), null, 0, -1, null).deepUnpack();
    Gio.Subprocess.new(['kill', String(pid)], 0).wait(null);
}

const logic = new TextDecoder().decode(GLib.file_get_contents(`${extension}/lib/logic.js`)[1]);
check('logic.js is a module without QML pragmas', !logic.includes('.pragma') && Logic.ApiVersion === 1);

const events = [];
const replies = [];
const client = new BackendClient({
    onChanged: what => events.push(what),
    onReplied: (member, ok, message) => replies.push({member, ok, message}),
    graceMs: 400, retryMinMs: 200, retryMaxMs: 400,
});
check('starts connecting', client.status === 'connecting');
check('activates the backend and connects', await until(() => client.connected));
check('gets the metrics', client.metrics.some(metric => metric.id === 'cpu') && client.metricsCurrent);
check('gets the runner catalogue', await until(() => client.runnerCatalog !== null));
const runner = Logic.runnerToShow(client.runnerCatalog);
check('the runner has frames to load', runner !== null && runner.frames.every(uri =>
    Gio.File.new_for_uri(uri).query_exists(null)));
events.length = 0;
check('follows the deltas', await until(() => events.includes('metrics')));
check('the rows have the three categories in order', Logic.metricRows(client.metrics, {}, client.settings)
    .every((row, i, rows) => i === 0 || Logic.Categories.indexOf(rows[i - 1].category) <= Logic.Categories.indexOf(row.category)));

client.setSetting('speedMode', 'slow-down');
check('a setting comes back as a signal', await until(() => client.settings.speedMode === 'slow-down'));
client.setSetting('speedMode', 'sideways');
check('a refused setting reports the reason', await until(() => replies.some(({member, ok, message}) =>
    member === 'SetSetting' && !ok && message.length > 0 && !message.includes('GDBus.Error'))));
client.refreshCustomMetric('custom:/nowhere.json');
check('a refused refresh reports the reason', await until(() => replies.some(({member, ok}) =>
    member === 'RefreshCustomMetric' && !ok)));

client.wantMetrics = false;
events.length = 0;
await sleep(1500);
check('metrics nobody shows are not parsed', !events.includes('metrics') && !client.metricsCurrent);
client.wantMetrics = true;
check('and are taken again when shown', await until(() => client.metricsCurrent && events.includes('metrics')));

GLib.file_set_contents(flag, '');
await terminate(Logic.ServiceName);
await sleep(150);
check('a lost backend keeps the values for a grace period', client.connected && client.metrics.length > 0);
check('then it is unavailable, with a reason', await until(() => client.status === 'unavailable')
    && client.statusMessage.length > 0);
GLib.unlink(flag);
check('it comes back by itself', await until(() => client.connected));

client.destroy();
events.length = 0;
await sleep(1200);
check('nothing arrives after destroy()', events.length === 0);
await terminate(Logic.ServiceName);
print(`${failures} failures`);
System.exit(failures === 0 ? 0 : 1);
