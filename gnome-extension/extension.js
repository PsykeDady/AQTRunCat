// AQTRunCat GNOME Shell extension (3.0.0): a native GNOME frontend of the
// AQTRunCat backend (aqtruncatd), with the same information as the KDE Plasma
// widget. It owns no metric engine: no sampling, no Custom Metrics, no
// Claude/Codex adapters, no second settings store. Everything comes from the
// backend's D-Bus API (lib/backend.js); lib/logic.js is the Plasma widget's
// own logic, turned into a module by the build.

import GObject from 'gi://GObject';

import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import * as PanelMenu from 'resource:///org/gnome/shell/ui/panelMenu.js';
import * as PopupMenu from 'resource:///org/gnome/shell/ui/popupMenu.js';

import {BackendClient} from './lib/backend.js';
import * as Logic from './lib/logic.js';
import {Popup} from './lib/popup.js';
import {RunnerView} from './lib/runner.js';
import {Tooltip} from './lib/tooltip.js';

const Indicator = GObject.registerClass(
class AQTRunCatIndicator extends PanelMenu.Button {
    constructor(extension) {
        super(0.5, 'AQTRunCat');
        this._settings = extension.getSettings();
        this._runner = null;

        this._view = new RunnerView();
        this.add_child(this._view);

        this._tooltip = new Tooltip();
        this._client = new BackendClient({
            wantMetrics: false,
            onChanged: what => this._backendChanged(what),
            onReplied: (_member, _ok, message) => this._popup.showMessage(message),
        });
        this._popup = new Popup({
            client: this._client,
            tooltip: this._tooltip,
            openPreferences: () => extension.openPreferences(),
            closeMenu: () => this.menu.close(),
        });
        const section = new PopupMenu.PopupMenuSection();
        section.actor.add_child(this._popup.actor);
        this.menu.addMenuItem(section);
        this.menu.actor.add_style_class_name('aqtruncat-menu');

        // Metrics are followed only while something shows them: the popup,
        // or the summary in the tooltip.
        this._tooltip.attach(this, () => this.menu.isOpen ? '' : this._hoverText());
        this.connect('notify::hover', () => this._updateWanted());
        this.menu.connect('open-state-changed', (_menu, open) => {
            this._updateWanted();
            if (open) {
                this._tooltip.hide();
                this._popup.update();
            }
        });
        this._settings.connectObject('changed', () => this._applyOptions(), this);
        this.connect('destroy', () => this._cleanUp());
        this._applyOptions();
        this._updateRunner();
    }

    _cleanUp() {
        this._settings.disconnectObject(this);
        this._client.destroy();
        this._popup.destroy();
        this._tooltip.destroy();
    }

    _applyOptions() {
        this._popup.setOptions({
            builtin: this._settings.get_boolean('show-builtin'),
            integration: this._settings.get_boolean('show-integrations'),
            custom: this._settings.get_boolean('show-custom'),
            details: this._settings.get_boolean('show-details'),
        });
        this._updatePlayback();
    }

    _updateWanted() {
        this._client.wantMetrics = this.menu.isOpen || this.hover;
    }

    _hoverText() {
        const {status, metrics, metricsCurrent} = this._client;
        return `AQTRunCat\n${Logic.hoverText(status, this._runner?.displayName ?? '', metrics, metricsCurrent)}`;
    }

    _backendChanged(what) {
        if (what === 'catalog') {
            this._updateRunner();
        } else if (what === 'runner') {
            this._updatePlayback();
            this._popup.updateHeader();
        } else if (what === 'status') {
            this._updatePlayback();
        }
        // The popup is brought up to date when it opens.
        if (this.menu.isOpen && what !== 'runner')
            this._popup.update();
        this._tooltip.update();
    }

    _updateRunner() {
        this._runner = Logic.runnerToShow(this._client.runnerCatalog);
        this._view.setRunner(this._runner);
        this._popup.setRunnerName(this._runner?.displayName ?? '');
        this._updatePlayback();
    }

    _updatePlayback() {
        const {connected, runner} = this._client;
        this._view.setPlayback(connected ? Number(runner.fps) || 0 : 0,
            connected && this._settings.get_boolean('animate'));
        // Disconnected: the runner stands still and fades a little.
        this._view.opacity = connected ? 255 : 128;
        this.accessible_name = 'AQTRunCat';
    }
});

export default class AQTRunCatExtension extends Extension {
    enable() {
        this._indicator = new Indicator(this);
        Main.panel.addToStatusArea(this.uuid, this._indicator);
    }

    disable() {
        this._indicator?.destroy();
        this._indicator = null;
    }
}
