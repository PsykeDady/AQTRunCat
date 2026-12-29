// AQTRunCat GNOME extension (3.0.0): client of the AQTRunCat backend
// (aqtruncatd) through its public D-Bus API only
// (docs/backend-dbus-api-cli.md). The same behaviour as the Plasma widget's
// BackendClient.qml; used by GNOME Shell and by the preferences window, so
// only Gio and GLib here. Every call is asynchronous.
//
// - First call (GetState) with D-Bus activation, then MetricsChanged deltas
//   by generation, RunnerChanged, SettingsChanged and IntegrationsChanged. A
//   gap or a lower generation (restarted backend) takes the whole state.
// - Backend gone: the values are kept for a 3 s grace period, then status
//   becomes "unavailable"; retries with a growing delay (3 s up to 30 s). A
//   new owner of the name is picked up at once.
// - Another major API version: "incompatible", no further calls until the
//   name changes owner.

import Gio from 'gi://Gio';
import GLib from 'gi://GLib';

import * as Logic from './logic.js';

const SETTINGS_NAME = 'io.github.psykedady.AQTRunCat.Settings';
const SETTINGS_PATH = '/io/github/psykedady/AQTRunCat/Settings';

export class BackendClient {
    // onChanged(what): "status" | "metrics" | "runner" | "catalog" |
    // "settings" | "integrations"; onReplied(member, ok, message).
    constructor({onChanged, onReplied = null, wantMetrics = true, graceMs = 3000, retryMinMs = 3000, retryMaxMs = 30000}) {
        this._onChanged = onChanged;
        this._onReplied = onReplied;
        this._wantMetrics = wantMetrics;
        this._graceMs = graceMs;
        this._retryMinMs = retryMinMs;
        this._retryMaxMs = retryMaxMs;

        // "connecting" | "connected" | "unavailable" | "incompatible"
        this.status = 'connecting';
        this.statusMessage = '';
        this.info = {};
        this.runner = {};
        this.settings = {};
        this.integrations = [];
        this.metrics = [];
        this.runnerCatalog = null;
        this.reloadingCustomMetrics = false;

        this._generation = 0;
        this._requesting = false;
        this._metricsStale = false;
        this._refreshing = new Set();
        this._graceId = 0;
        this._retryId = 0;
        this._retryMs = retryMinMs;
        this._cancellable = new Gio.Cancellable();
        this._bus = Gio.DBus.session;

        // Signals match the well-known name: they follow a restarted backend.
        this._signalId = this._bus.signal_subscribe(Logic.ServiceName, Logic.InterfaceName, null,
            Logic.ObjectPath, null, Gio.DBusSignalFlags.NONE,
            (_bus, _sender, _path, _iface, signal, parameters) => this._signal(signal, parameters));
        this._watchId = Gio.bus_watch_name_on_connection(this._bus, Logic.ServiceName,
            Gio.BusNameWatcherFlags.NONE,
            () => {
                this.resetRetry();
                this.refresh();
            },
            () => this._lost());
        this.refresh();
    }

    destroy() {
        this._onChanged = null;
        this._onReplied = null;
        this._cancellable.cancel();
        this._bus.signal_unsubscribe(this._signalId);
        Gio.bus_unwatch_name(this._watchId);
        this._stopGrace();
        this._stopRetry();
    }

    get connected() {
        return this.status === 'connected';
    }

    get hasRunnerCatalog() {
        return Logic.hasCapability(this.info, 'runners');
    }

    // metrics holds current values (not the ones from before they were last
    // skipped); the hover summary shows values only then.
    get metricsCurrent() {
        return this.connected && this._wantMetrics && !this._metricsStale;
    }

    // false: metric deltas are not parsed (nothing shows them); set back to
    // true, the metrics are taken again with GetMetrics.
    set wantMetrics(want) {
        if (want === this._wantMetrics)
            return;
        this._wantMetrics = want;
        if (want && this._metricsStale && this.connected)
            this._refreshMetrics();
    }

    _changed(what) {
        this._onChanged?.(what);
    }

    _replied(member, ok, message) {
        this._onReplied?.(member, ok, message);
    }

    _setStatus(status, message) {
        if (this.status === status && this.statusMessage === message)
            return;
        this.status = status;
        this.statusMessage = message;
        this._changed('status');
    }

    // onDone(ok, value or null, error text); never after destroy().
    _call(member, parameters, onDone) {
        this._bus.call(Logic.ServiceName, Logic.ObjectPath, Logic.InterfaceName, member, parameters,
            null, Gio.DBusCallFlags.NONE, -1, this._cancellable, (bus, result) => {
                let value = null;
                try {
                    [value = null] = bus.call_finish(result).deepUnpack();
                } catch (error) {
                    if (!this._cancellable.is_cancelled())
                        onDone(false, null, errorMessage(error));
                    return;
                }
                if (!this._cancellable.is_cancelled())
                    onDone(true, value, '');
            });
    }

    // Whole state: start, recovery, resynchronisation.
    refresh() {
        if (this._requesting)
            return;
        this._requesting = true;
        this._call('GetState', null, (ok, value, message) => {
            this._requesting = false;
            if (!ok) {
                this._failed(message);
                return;
            }
            const state = Logic.parse(value);
            if (!state) {
                this._failed('the backend sent an unreadable state');
                return;
            }
            this._stopGrace();
            if (state.api !== Logic.ApiVersion) {
                this._stopRetry();
                this._setStatus('incompatible', `This extension needs AQTRunCat API ${Logic.ApiVersion}; the running backend has API ${state.api}.`);
                return;
            }
            this.resetRetry();
            this.info = state.info || {};
            this._generation = Number(state.generation) || 0;
            this.metrics = Array.isArray(state.metrics) ? state.metrics : [];
            this._metricsStale = false;
            this.settings = state.settings || {};
            this.integrations = Array.isArray(state.integrations) ? state.integrations : [];
            const runnerChanged = this.runner.runnerId !== (state.runner || {}).runnerId;
            this.runner = state.runner || {};
            this._setStatus('connected', '');
            for (const what of ['settings', 'metrics', 'runner', 'integrations'])
                this._changed(what);
            if (runnerChanged || !this.runnerCatalog)
                this.reloadRunners();
        });
    }

    _refreshMetrics() {
        this._call('GetMetrics', null, (ok, value) => {
            const payload = ok ? Logic.parse(value) : null;
            if (!payload) {
                this.refresh();
                return;
            }
            this._generation = Number(payload.generation) || 0;
            this.metrics = Array.isArray(payload.metrics) ? payload.metrics : [];
            this._metricsStale = false;
            this._changed('metrics');
        });
    }

    reloadRunners() {
        if (!this.hasRunnerCatalog) {
            this.runnerCatalog = null;
            this._changed('catalog');
            return;
        }
        this._call('GetRunners', null, (ok, value) => {
            const catalog = ok ? Logic.parse(value) : null;
            if (catalog) {
                this.runnerCatalog = catalog;
                this._changed('catalog');
            }
        });
    }

    _failed(message) {
        if (this.status === 'connected' || this.status === 'connecting')
            this._startGrace();
        this._failure = message;
        if (this.status === 'unavailable')
            this._setStatus('unavailable', message);
        this._startRetry();
    }

    // The backend left the bus: keep the values for the grace period.
    _lost() {
        if (this.status === 'incompatible') {
            this._setStatus('connecting', '');
            this._startRetry();
            return;
        }
        if (this.status !== 'unavailable')
            this._startGrace();
        this._startRetry();
    }

    // The "Retry" button.
    retry() {
        this.resetRetry();
        this.refresh();
    }

    resetRetry() {
        this._stopRetry();
        this._retryMs = this._retryMinMs;
    }

    _startGrace() {
        if (this._graceId)
            return;
        this._graceId = GLib.timeout_add(GLib.PRIORITY_DEFAULT, this._graceMs, () => {
            this._graceId = 0;
            this._setStatus('unavailable', this._failure || 'The AQTRunCat backend (aqtruncatd) is not running.');
            return GLib.SOURCE_REMOVE;
        });
    }

    _stopGrace() {
        if (this._graceId)
            GLib.source_remove(this._graceId);
        this._graceId = 0;
        this._failure = '';
    }

    _startRetry() {
        if (this._retryId)
            return;
        this._retryId = GLib.timeout_add(GLib.PRIORITY_DEFAULT, this._retryMs, () => {
            this._retryId = 0;
            this._retryMs = Math.min(this._retryMaxMs, this._retryMs * 2);
            this.refresh();
            this._startRetry();
            return GLib.SOURCE_REMOVE;
        });
    }

    _stopRetry() {
        if (this._retryId)
            GLib.source_remove(this._retryId);
        this._retryId = 0;
    }

    _signal(signal, parameters) {
        if (!this.connected)
            return;
        if (signal === 'MetricsChanged') {
            this._metricsChanged(parameters);
            return;
        }
        const value = Logic.parse(parameters.deepUnpack()[0]);
        if (!value)
            return;
        if (signal === 'RunnerChanged') {
            const runnerChanged = this.runner.runnerId !== value.runnerId;
            this.runner = value;
            this._changed('runner');
            if (runnerChanged)
                this.reloadRunners();
        } else if (signal === 'SettingsChanged') {
            this.settings = value;
            this._changed('settings');
        } else if (signal === 'IntegrationsChanged' && Array.isArray(value)) {
            this.integrations = value;
            this._changed('integrations');
        }
    }

    _metricsChanged(parameters) {
        if (this._requesting)
            return;
        const next = Number(parameters.get_child_value(0).get_uint64());
        const action = Logic.deltaAction(this._generation, next);
        if (action === 'ignore')
            return;
        if (!this._wantMetrics || this._metricsStale) {
            // Not shown (or GetMetrics on its way): skip the parsing.
            this._metricsStale = true;
            this._generation = next;
            return;
        }
        const delta = action === 'apply' ? Logic.parse(parameters.get_child_value(1).get_string()[0]) : null;
        const updated = delta ? Logic.applyDelta(this.metrics, delta) : null;
        if (!updated) {
            this.refresh();
            return;
        }
        this._generation = next;
        this.metrics = updated;
        this._changed('metrics');
    }

    // --- writes (the backend validates; effects come back as signals) ---

    _write(member, signature, values, toMessage = () => '') {
        this._call(member, signature ? new GLib.Variant(signature, values) : null,
            (ok, result, message) => this._replied(member, ok, ok ? toMessage(result) : message));
    }

    setSetting(key, value) {
        this._write('SetSetting', '(ss)', [key, JSON.stringify(value)]);
    }

    setIntegrationEnabled(id, enabled) {
        this._write('SetIntegrationEnabled', '(sb)', [id, enabled], result => String(result || ''));
    }

    setIntegrationLiveUpdates(id, on) {
        this._write('SetIntegrationLiveUpdates', '(sb)', [id, on], result => String(result || ''));
    }

    registerCustomMetric(path) {
        this._write('RegisterCustomMetric', '(s)', [path]);
    }

    unregisterCustomMetric(path) {
        this._write('UnregisterCustomMetric', '(s)', [path]);
    }

    setCustomMetricEnabled(path, enabled) {
        this._write('SetCustomMetricEnabled', '(sb)', [path, enabled]);
    }

    reloadCustomMetrics() {
        if (this.reloadingCustomMetrics)
            return;
        this.reloadingCustomMetrics = true;
        this._call('ReloadCustomMetrics', null, (ok, result, message) => {
            this.reloadingCustomMetrics = false;
            this._replied('ReloadCustomMetrics', ok, ok
                ? Logic.reloadSummary(Logic.parse(result)) : Logic.reloadFailure(message));
        });
    }

    // A fresh sample of a Custom Metric or of a group's enabled metrics. A
    // request for an id still waiting is dropped.
    refreshCustomMetric(id) {
        if (!this.connected) {
            this._replied('RefreshCustomMetric', false, 'The AQTRunCat backend is not running.');
            return;
        }
        if (this._refreshing.has(id))
            return;
        this._refreshing.add(id);
        this._call('RefreshCustomMetric', new GLib.Variant('(s)', [id]), (ok, result, message) => {
            this._refreshing.delete(id);
            this._replied('RefreshCustomMetric', ok, ok ? Logic.refreshSummary(Logic.parse(result)) : message);
        });
    }

    // Opens or raises the shared AQTRunCat Settings window.
    openApplicationSettings() {
        this._bus.call(SETTINGS_NAME, SETTINGS_PATH, SETTINGS_NAME, 'Show', null, null,
            Gio.DBusCallFlags.NONE, -1, this._cancellable, (bus, result) => {
                try {
                    bus.call_finish(result);
                } catch {
                    if (!this._cancellable.is_cancelled())
                        this._replied('OpenSettings', false, 'Could not open AQTRunCat Settings.');
                }
            });
    }
}

function errorMessage(error) {
    if (error instanceof GLib.Error)
        Gio.DBusError.strip_remote_error(error);
    return error.message || 'unknown error';
}
