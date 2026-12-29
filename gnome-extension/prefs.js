// AQTRunCat GNOME extension (3.0.0): preferences, the same options as the
// Plasma widget's configuration pages. "Extension" holds the extension's own
// presentation options (GSettings); "AQTRunCat" the settings shared by every
// frontend, through the backend's API: they apply at once, and a change made
// elsewhere shows up here.

import Adw from 'gi://Adw';
import Gio from 'gi://Gio';
import Gtk from 'gi://Gtk';
import Pango from 'gi://Pango';

import {ExtensionPreferences} from 'resource:///org/gnome/Shell/Extensions/js/extensions/prefs.js';

import {BackendClient} from './lib/backend.js';
import * as Logic from './lib/logic.js';

export default class AQTRunCatPreferences extends ExtensionPreferences {
    fillPreferencesWindow(window) {
        window.search_enabled = true;
        window.add(extensionPage(this.getSettings(), window));
        const shared = new SharedSettings(window);
        window.add(shared.page);
        window.connect('close-request', () => {
            shared.destroy();
            return false;
        });
    }
}

function extensionPage(settings, window) {
    const page = new Adw.PreferencesPage({title: 'Extension', icon_name: 'application-x-addon-symbolic'});
    const add = (group, key, title, subtitle = '') => {
        const row = new Adw.SwitchRow({title, subtitle});
        settings.bind(key, row, 'active', Gio.SettingsBindFlags.DEFAULT);
        group.add(row);
    };
    const panel = new Adw.PreferencesGroup({title: 'Panel'});
    add(panel, 'animate', 'Animate the runner',
        'Its speed follows the CPU load, as computed by the AQTRunCat backend.');
    page.add(panel);
    const popup = new Adw.PreferencesGroup({title: 'Popup'});
    add(popup, 'show-builtin', 'Built-in Metrics');
    add(popup, 'show-integrations', 'Integrations', 'Claude Code, Codex');
    add(popup, 'show-custom', 'Custom Metrics');
    add(popup, 'show-details', 'Detail lines', 'Used / total, reset times');
    page.add(popup);
    // The bindings live as long as the settings object.
    window.aqtruncatSettings = settings;
    return page;
}

class SharedSettings {
    constructor(window) {
        this._window = window;
        this._updating = false;
        this._keys = new Map(); // what each dynamic part was built from
        this._dynamicRows = new Map();
        this.page = new Adw.PreferencesPage({title: 'AQTRunCat', icon_name: 'emblem-system-symbolic'});

        this._backendGroup = new Adw.PreferencesGroup({
            description: 'Shared by the extension, the tray application, the Plasma widget and aqtruncatctl. Changes apply at once.',
        });
        this._backendRow = new Adw.ActionRow({title: 'Backend'});
        const openSettings = new Gtk.Button({label: 'Open AQTRunCat Settings', valign: Gtk.Align.CENTER});
        openSettings.connect('clicked', () => this._client.openApplicationSettings());
        this._backendRow.add_suffix(openSettings);
        this._backendGroup.add(this._backendRow);
        this.page.add(this._backendGroup);

        this._runnerGroup = this._group('Runner');
        this._runner = this._combo(this._runnerGroup, 'Runner', index => {
            const runner = this._runners[index];
            if (runner?.valid)
                this._client.setSetting('runnerId', runner.id);
            else
                this._update(); // an invalid one cannot be chosen
        });
        this._speed = this._choice(this._runnerGroup, 'Speed', 'speedMode',
            [{text: 'Normal', value: 'normal'}, {text: 'Slow down', value: 'slow-down'}]);

        this._networkGroup = this._group('Network');
        this._network = this._choice(this._networkGroup, 'Interfaces', 'networkMode',
            [{text: 'Automatic (physical interfaces)', value: 'automatic'}, {text: 'Manual selection', value: 'manual'}]);

        this._builtinGroup = this._group('Built-in Metrics',
            'Update checks only read: by default the metadata the system already downloaded. FPS comes from the log MangoHud writes while it logs a game.');
        this._gpuChoices = [];
        this._gpu = this._combo(this._builtinGroup, 'Metrics Bar GPU',
            index => this._client.setSetting('gpuDevice', this._gpuChoices[index].value));
        this._fps = this._choice(this._builtinGroup, 'FPS source', 'fpsSource',
            [{text: 'MangoHud log', value: 'mangohud'}, {text: 'Off', value: 'off'}]);
        this._switches = [
            ['showCpuTemperature', 'Show CPU temperature'],
            ['showGpuMemory', 'Show GPU memory'],
            ['showGpuTemperature', 'Show GPU temperature'],
            ['showFps', 'Show FPS'],
        ].map(([key, title]) => [key, this._switch(this._builtinGroup, title,
            active => this._client.setSetting(key, active))]);
        this._interval = this._choice(this._builtinGroup, 'Check for updates', 'updatesIntervalMinutes',
            Logic.updatesIntervalChoices());
        this._remote = this._switch(this._builtinGroup, 'Download fresh package metadata',
            active => this._client.setSetting('updatesRemoteRefresh', active));
        this._remote.subtitle = 'Uses the network';

        this._integrationsGroup = this._group('Integrations');

        this._customGroup = this._group('Custom Metrics');
        const buttons = new Gtk.Box({spacing: 6});
        const addFile = new Gtk.Button({icon_name: 'list-add-symbolic', tooltip_text: 'Add Custom Metrics file…', css_classes: ['flat']});
        addFile.connect('clicked', () => this._chooseFile());
        this._reload = new Gtk.Button({
            icon_name: 'view-refresh-symbolic', css_classes: ['flat'],
            tooltip_text: 'Read the Custom Metrics files again and apply the metrics and groups that were added, changed or removed',
        });
        this._reload.connect('clicked', () => {
            this._client.reloadCustomMetrics();
            this._reload.sensitive = false;
        });
        buttons.append(addFile);
        buttons.append(this._reload);
        this._customGroup.header_suffix = buttons;

        this._client = new BackendClient({
            onChanged: () => this._update(),
            onReplied: (member, ok, message) => {
                if (message)
                    window.add_toast(new Adw.Toast({title: message, use_markup: false, timeout: ok ? 5 : 10}));
                // A refused write: the backend's state decides.
                this._keys.clear();
                this._update();
            },
        });
        this._update();
    }

    destroy() {
        this._client.destroy();
    }

    _group(title, description = '') {
        const group = new Adw.PreferencesGroup({title, description});
        this.page.add(group);
        return group;
    }

    _combo(group, title, onSelected) {
        const row = new Adw.ComboRow({title});
        const factory = new Gtk.SignalListItemFactory();
        factory.connect('setup', (_factory, item) => {
            item.child = new Gtk.Label({xalign: 0, ellipsize: Pango.EllipsizeMode.END, max_width_chars: 40});
        });
        factory.connect('bind', (_factory, item) => (item.child.label = item.item.string));
        row.factory = factory;
        row.connect('notify::selected', () => {
            if (!this._updating && row.selected !== Gtk.INVALID_LIST_POSITION)
                onSelected(row.selected);
        });
        group.add(row);
        return row;
    }

    // A ComboRow over fixed {text, value} choices of one backend setting.
    _choice(group, title, key, choices) {
        const row = this._combo(group, title, index => this._client.setSetting(key, choices[index].value));
        this._setChoices(row, choices.map(choice => choice.text));
        return {row, select: value => (row.selected = position(Logic.indexOfValue(choices, value)))};
    }

    _setChoices(row, texts) {
        const key = JSON.stringify(texts);
        if (this._keys.get(row) === key)
            return;
        this._keys.set(row, key);
        this._updating = true;
        row.model = Gtk.StringList.new(texts);
        this._updating = false;
    }

    _switch(group, title, onToggled) {
        const row = new Adw.SwitchRow({title, use_markup: false});
        row.connect('notify::active', () => {
            if (!this._updating)
                onToggled(row.active);
        });
        group.add(row);
        return row;
    }

    // Rebuilds the rows of a group only when what they show changed.
    _dynamic(group, data, build) {
        const key = JSON.stringify(data);
        if (this._keys.get(group) === key)
            return;
        this._keys.set(group, key);
        for (const row of this._dynamicRows.get(group) ?? [])
            group.remove(row);
        const rows = data.map(build);
        rows.forEach(row => group.add(row));
        this._dynamicRows.set(group, rows);
    }

    _update() {
        const client = this._client;
        if (!client)
            return; // still in its constructor
        const {connected, settings, status} = client;
        this._backendRow.subtitle = connected
            ? `aqtruncatd ${client.info.version || '?'} (API ${client.info.api})`
            : status === 'connecting' ? 'Connecting to the AQTRunCat backend…'
                : status === 'incompatible' ? client.statusMessage
                    : `The AQTRunCat backend (aqtruncatd) is not running: settings cannot be changed now. ${client.statusMessage}`;
        for (const group of [this._runnerGroup, this._networkGroup, this._builtinGroup, this._integrationsGroup, this._customGroup])
            group.sensitive = connected;
        if (!connected)
            return;

        const catalog = client.runnerCatalog;
        this._runners = Array.isArray(catalog?.runners) ? catalog.runners : [];
        this._runner.visible = client.hasRunnerCatalog;
        this._setChoices(this._runner, this._runners.map(runner => runner.displayName
            + (runner.source === 'user' ? ' (user)' : '')
            + (runner.valid ? '' : ` — invalid: ${runner.error}`)));
        this._gpuChoices = Logic.gpuChoices(client.metrics, settings.gpuDevice);
        this._setChoices(this._gpu, this._gpuChoices.map(choice => choice.text));

        this._updating = true;
        this._runner.selected = position(this._runners.findIndex(runner => runner.id === catalog?.selected));
        this._speed.select(settings.speedMode === 'slow-down' ? 'slow-down' : 'normal');
        this._network.select(settings.networkMode === 'manual' ? 'manual' : 'automatic');
        this._builtinGroup.visible = settings.gpuDevice !== undefined;
        this._gpu.selected = position(Logic.indexOfValue(this._gpuChoices, settings.gpuDevice));
        this._fps.select(settings.fpsSource === 'off' ? 'off' : 'mangohud');
        for (const [key, row] of this._switches)
            row.active = settings[key] !== false;
        this._interval.select(settings.updatesIntervalMinutes);
        this._remote.sensitive = settings.updatesIntervalMinutes > 0;
        this._remote.active = settings.updatesRemoteRefresh === true;
        this._reload.sensitive = !client.reloadingCustomMetrics;
        this._updating = false;

        this._updateInterfaces();
        this._updateIntegrations();
        this._updateCustomMetrics();
    }

    _updateInterfaces() {
        const {settings, metrics} = this._client;
        const download = metrics.find(metric => metric.id === 'network.download');
        const interfaces = settings.networkMode === 'manual' ? download?.data?.interfaces ?? [] : [];
        const chosen = settings.networkInterfaces || [];
        this._dynamic(this._networkGroup, interfaces.map(({name}) => ({name, active: chosen.includes(name)})),
            ({name, active}) => {
                const row = new Adw.SwitchRow({title: name, use_markup: false, active});
                row.connect('notify::active', () => {
                    const others = (this._client.settings.networkInterfaces || []).filter(other => other !== name);
                    this._client.setSetting('networkInterfaces', row.active ? [...others, name] : others);
                });
                return row;
            });
    }

    _updateIntegrations() {
        const shown = this._client.integrations.map(({id, title, adapterInstalled, enabled, liveUpdates, liveError, providerFound}) =>
            ({id, title, adapterInstalled, enabled, live: liveUpdates === 'on', liveError, providerFound}));
        this._dynamic(this._integrationsGroup, shown, integration => {
            const row = new Adw.ExpanderRow({
                title: integration.title,
                use_markup: false,
                expanded: true,
                sensitive: integration.adapterInstalled,
                subtitle: !integration.adapterInstalled ? 'Not installed'
                    : integration.liveError || (integration.enabled && !integration.providerFound
                        ? `${integration.title} was not found on this computer.` : ''),
            });
            const enabled = new Adw.SwitchRow({title: 'Enabled', active: integration.enabled});
            enabled.connect('notify::active', () => this._client.setIntegrationEnabled(integration.id, enabled.active));
            const live = new Adw.SwitchRow({title: 'Live updates', active: integration.live, sensitive: integration.enabled});
            live.connect('notify::active', () => this._client.setIntegrationLiveUpdates(integration.id, live.active));
            row.add_row(enabled);
            row.add_row(live);
            return row;
        });
    }

    _updateCustomMetrics() {
        this._customGroup.description = `Files found in ${this._client.info.customMetricsDirectory || 'the discovery directory'}`
            + ' are used automatically; other files can be registered here.';
        const sources = this._client.metrics.filter(metric => metric.category === 'custom');
        const depth = metric => {
            let level = 0;
            let parent = metric.data?.groupId;
            while (parent && level < 8) {
                const group = sources.find(source => source.data?.sourceId === parent);
                if (!group)
                    break;
                ++level;
                parent = group.data.groupId;
            }
            return level;
        };
        this._dynamic(this._customGroup, sources.map(metric => ({
            title: metric.title,
            path: metric.data?.path ?? '',
            file: metric.data?.explicitPath || metric.data?.path || '',
            explicit: metric.data?.explicit === true,
            // The file's own "enabled": a child of a disabled group stays inactive.
            own: metric.data?.configuredEnabled ?? metric.enabled !== false,
            switchable: typeof metric.enabled === 'boolean',
            inactive: metric.enabled === false,
            depth: depth(metric),
            warnings: Logic.metricWarnings(metric),
        })), source => {
            const row = new Adw.ActionRow({
                title: source.title,
                subtitle: [source.path, ...source.warnings.map(warning => `Warning: ${warning}`)].join('\n'),
                use_markup: false,
                subtitle_lines: 0,
                margin_start: source.depth * 18,
            });
            if (source.inactive)
                row.add_css_class('dim-label');
            if (source.explicit) {
                const remove = new Gtk.Button({icon_name: 'list-remove-symbolic', tooltip_text: 'Remove', valign: Gtk.Align.CENTER, css_classes: ['flat']});
                remove.connect('clicked', () => this._client.unregisterCustomMetric(source.file));
                row.add_suffix(remove);
            }
            if (source.switchable) {
                const toggle = new Gtk.Switch({active: source.own, valign: Gtk.Align.CENTER});
                toggle.connect('notify::active', () => this._client.setCustomMetricEnabled(source.file, toggle.active));
                row.add_suffix(toggle);
                row.activatable_widget = toggle;
            }
            return row;
        });
    }

    _chooseFile() {
        const filter = new Gtk.FileFilter({name: 'JSON files (*.json)'});
        filter.add_suffix('json');
        const filters = new Gio.ListStore({item_type: Gtk.FileFilter});
        filters.append(filter);
        const dialog = new Gtk.FileDialog({title: 'Custom Metrics file', filters});
        dialog.open(this._window, null, (_dialog, result) => {
            try {
                this._client.registerCustomMetric(dialog.open_finish(result).get_path());
            } catch {
                // Dismissed.
            }
        });
    }
}

function position(index) {
    return index >= 0 ? index : Gtk.INVALID_LIST_POSITION;
}
