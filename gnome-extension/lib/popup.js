// AQTRunCat GNOME extension (3.0.0): the popup, with the same content as the
// Plasma widget's (FullRepresentation.qml, MetricDelegate.qml): Built-in
// Metrics, Integrations and Custom Metrics by the backend's "category" only.
// Everything shown is the backend's text, arranged by the shared logic.js;
// a missing value is never 0 and has no bar.

import Atk from 'gi://Atk';
import Clutter from 'gi://Clutter';
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import GObject from 'gi://GObject';
import Pango from 'gi://Pango';
import St from 'gi://St';

import {ensureActorVisibleInScrollView} from 'resource:///org/gnome/shell/misc/animationUtils.js';

import * as Logic from './logic.js';

const VERTICAL = Clutter.Orientation.VERTICAL;
const MESSAGE_MS = 3000;
const SECONDARY_OPACITY = 178; // 70 %, as in the Plasma widget
const CELL_SPACING = 14;
const CELL_ROW_SPACING = 6;
const DIM_OPACITY = 153;       // 60 %
const SECTION_TITLES = {builtin: 'Built-in Metrics', integration: 'Integrations', custom: 'Custom Metrics'};

function label(styleClass, params = {}) {
    return new St.Label({style_class: styleClass, y_align: Clutter.ActorAlign.CENTER, ...params});
}

function wrappingLabel(styleClass) {
    const actor = label(styleClass, {x_expand: true, opacity: SECONDARY_OPACITY});
    actor.clutter_text.set({
        line_wrap: true,
        line_wrap_mode: Pango.WrapMode.WORD_CHAR,
        ellipsize: Pango.EllipsizeMode.NONE,
    });
    return actor;
}

// "" hides the label.
function setText(actor, text) {
    if (actor.text !== text)
        actor.text = text;
    actor.visible = text.length > 0;
}

function setClass(actor, styleClass, on) {
    if (on)
        actor.add_style_class_name(styleClass);
    else
        actor.remove_style_class_name(styleClass);
}

// source: a theme icon name or a file:// URL (Logic.iconSource); "" hides it.
function setIcon(actor, source) {
    if (actor.aqtSource === source)
        return;
    actor.aqtSource = source;
    actor.visible = source.length > 0;
    if (source.length > 0) {
        actor.gicon = source.startsWith('file://')
            ? new Gio.FileIcon({file: Gio.File.new_for_uri(source)})
            : Gio.ThemedIcon.new_with_default_fallbacks(source);
    }
}

function stateIcon(state, warning, icon) {
    if (state === 'error')
        return 'dialog-error-symbolic';
    if (state === 'unavailable' || warning)
        return 'dialog-warning-symbolic';
    return state === 'pending' ? 'content-loading-symbolic' : icon;
}

const Bar = GObject.registerClass(
class AQTRunCatBar extends St.Widget {
    constructor() {
        super({style_class: 'aqtruncat-bar', x_expand: true, accessible_role: Atk.Role.PROGRESS_BAR});
        this._fill = new St.Widget({style_class: 'aqtruncat-bar-fill'});
        this.add_child(this._fill);
        this._fraction = 0;
    }

    // null: no bar at all.
    setFraction(fraction) {
        this.visible = fraction !== null;
        if (fraction === null || fraction === this._fraction)
            return;
        this._fraction = fraction;
        this.queue_relayout();
    }

    vfunc_allocate(box) {
        this.set_allocation(box);
        const content = this.get_theme_node().get_content_box(box);
        const width = Math.round((content.x2 - content.x1) * this._fraction);
        if (this.text_direction === Clutter.TextDirection.RTL)
            content.x1 = content.x2 - width;
        else
            content.x2 = content.x1 + width;
        this._fill.allocate(content);
    }
});

// Children side by side at their natural size, wrapping to the width (Clutter's
// FlowLayout aligns them in columns and requests too little height).
const WrapBox = GObject.registerClass(
class AQTRunCatWrapBox extends St.Widget {
    constructor() {
        super({x_expand: true});
    }

    // Calls place(child, x, y, width, height); returns the total height.
    _arrange(availableWidth, place) {
        const {scale_factor: scale} = St.ThemeContext.get_for_stage(global.stage);
        let x = 0, y = 0, lineHeight = 0;
        for (const child of this.get_children()) {
            if (!child.visible)
                continue;
            const [, natural] = child.get_preferred_width(-1);
            const width = Math.min(natural, availableWidth);
            const [, height] = child.get_preferred_height(width);
            if (x > 0 && x + width > availableWidth) {
                x = 0;
                y += lineHeight + CELL_ROW_SPACING * scale;
                lineHeight = 0;
            }
            place?.(child, x, y, width, height);
            x += width + CELL_SPACING * scale;
            lineHeight = Math.max(lineHeight, height);
        }
        return y + lineHeight;
    }

    vfunc_get_preferred_width(_forHeight) {
        return [0, 0]; // as wide as the row
    }

    vfunc_get_preferred_height(forWidth) {
        const height = this._arrange(forWidth < 0 ? Infinity : forWidth, null);
        return [height, height];
    }

    vfunc_allocate(box) {
        this.set_allocation(box);
        this._arrange(box.get_width(), (child, x, y, width, height) =>
            child.allocate(new Clutter.ActorBox({x1: x, y1: y, x2: x + width, y2: y + height})));
    }
});

// The icon of a Custom Metric (or integration, or group): a click asks the
// backend for a fresh sample. Not refreshable: a plain icon.
class RefreshIcon {
    constructor(popup) {
        this._icon = new St.Icon({style_class: 'aqtruncat-icon'});
        this.actor = new St.Button({
            style_class: 'aqtruncat-refresh',
            child: this._icon,
            track_hover: true,
            y_align: Clutter.ActorAlign.CENTER,
        });
        this.actor.connect('clicked', () => popup.client.refreshCustomMetric(this._id));
        this.actor.connect('key-focus-in', () => popup.reveal(this.actor));
        popup.tooltip.attach(this.actor, () => this.actor.reactive ? this.actor.accessible_name : '');
    }

    update(id, source, refreshable, group) {
        this._id = id;
        setIcon(this._icon, source);
        this.actor.visible = source.length > 0;
        this.actor.reactive = refreshable;
        this.actor.can_focus = refreshable;
        this.actor.accessible_name = !refreshable ? '' : group ? 'Refresh the group now' : 'Refresh now';
    }
}

class WarningLine {
    constructor() {
        this.actor = new St.BoxLayout({style_class: 'aqtruncat-line', x_expand: true});
        this.actor.add_child(new St.Icon({
            style_class: 'aqtruncat-icon', icon_name: 'dialog-warning-symbolic', y_align: Clutter.ActorAlign.START,
        }));
        this._text = wrappingLabel('aqtruncat-detail');
        this.actor.add_child(this._text);
    }

    update(text) {
        setText(this._text, text);
    }
}

// One value of a multi-value metric (quota windows, CPU usage and
// temperature, GPU fields), one per line.
class ItemLine {
    constructor(popup) {
        this._popup = popup;
        this.actor = new St.BoxLayout({style_class: 'aqtruncat-item', orientation: VERTICAL, x_expand: true});
        const head = new St.BoxLayout({style_class: 'aqtruncat-line', x_expand: true});
        this._icon = new St.Icon({style_class: 'aqtruncat-icon', visible: false});
        this._title = label('aqtruncat-title', {x_expand: true});
        this._value = label('aqtruncat-value');
        head.add_child(this._icon);
        head.add_child(this._title);
        head.add_child(this._value);
        this._bar = new Bar();
        this._detail = wrappingLabel('aqtruncat-detail');
        this.actor.add_child(head);
        this.actor.add_child(this._bar);
        this.actor.add_child(this._detail);
    }

    update(item) {
        const failed = item.state === 'error' || item.state === 'unavailable';
        setIcon(this._icon, failed || item.warning ? stateIcon(item.state, item.warning, '') : '');
        this._title.text = item.title;
        this._value.text = item.value;
        this._value.opacity = item.warning ? DIM_OPACITY : 255;
        this._bar.setFraction(item.fraction);
        setText(this._detail, this._popup.showDetails || item.warning ? item.detail : '');
        this.actor.accessible_name = `${item.title}: ${item.value}${item.warning ? ` (${item.detail})` : ''}`;
    }
}

// A group's child: a compact cell, side by side with the others.
class GroupCell {
    constructor(popup) {
        this.actor = new St.BoxLayout({
            style_class: 'aqtruncat-cell', orientation: VERTICAL, reactive: true, track_hover: true,
        });
        const head = new St.BoxLayout({style_class: 'aqtruncat-line'});
        this._state = new St.Icon({style_class: 'aqtruncat-icon', visible: false});
        this._icon = new RefreshIcon(popup);
        this._title = label('aqtruncat-title');
        this._value = label('aqtruncat-value');
        head.add_child(this._state);
        head.add_child(this._icon.actor);
        head.add_child(this._title);
        head.add_child(this._value);
        this._bar = new Bar();
        this._warnings = new St.BoxLayout({orientation: VERTICAL});
        this._warningLines = [];
        this.actor.add_child(head);
        this.actor.add_child(this._bar);
        this.actor.add_child(this._warnings);
        this._detail = '';
        popup.tooltip.attach(this.actor, () => this._detail);
    }

    update(cell) {
        const failed = cell.state === 'error' || cell.state === 'unavailable';
        setIcon(this._state, failed ? stateIcon(cell.state, false, '') : '');
        this._icon.update(cell.metricId, cell.icon || '', cell.refreshable === true, false);
        this._title.text = cell.title;
        this._value.text = cell.value;
        setClass(this._value, 'aqtruncat-strong', cell.state === 'ok');
        this._value.opacity = cell.state === 'ok' ? 255 : DIM_OPACITY;
        this._bar.setFraction(cell.fraction);
        this._detail = cell.detail;
        syncLines(this._warnings, this._warningLines, cell.warnings || [], () => new WarningLine());
        this.actor.accessible_name = `${cell.title}: ${cell.value}`;
    }
}

// Brings lines (and the box showing them) to data with the least changes.
function syncLines(box, lines, data, create) {
    while (lines.length > data.length)
        lines.pop().actor.destroy();
    while (lines.length < data.length) {
        const line = create();
        lines.push(line);
        box.add_child(line.actor);
    }
    lines.forEach((line, i) => line.update(data[i]));
    box.visible = data.length > 0;
}

// One Logic.metricRows() row.
class MetricRow {
    constructor(popup) {
        this._popup = popup;
        this._key = '';
        this.actor = new St.BoxLayout({
            style_class: 'aqtruncat-row', orientation: VERTICAL, x_expand: true,
            reactive: true, track_hover: true, can_focus: true,
        });
        const head = new St.BoxLayout({style_class: 'aqtruncat-line', x_expand: true});
        this._icon = new RefreshIcon(popup);
        this._title = label('aqtruncat-title', {x_expand: true});
        this._value = label('aqtruncat-value');
        head.add_child(this._icon.actor);
        head.add_child(this._title);
        head.add_child(this._value);
        this._bar = new Bar();
        this._detail = wrappingLabel('aqtruncat-detail');
        this._cells = new WrapBox();
        this._items = new St.BoxLayout({style_class: 'aqtruncat-items', orientation: VERTICAL, x_expand: true});
        this._warnings = new St.BoxLayout({orientation: VERTICAL, x_expand: true});
        this._cellLines = [];
        this._itemLines = [];
        this._warningLines = [];
        for (const child of [head, this._bar, this._detail, this._cells, this._items, this._warnings])
            this.actor.add_child(child);
        this._toolTip = '';
        popup.tooltip.attach(this.actor, () => this._toolTip);
        this.actor.connect('key-focus-in', () => popup.reveal(this.actor));
    }

    update(row) {
        const {showDetails} = this._popup;
        const key = `${showDetails}${JSON.stringify(row)}`;
        if (key === this._key)
            return;
        this._key = key;
        const ok = row.state === 'ok';
        const items = JSON.parse(row.itemsJson);
        this._icon.update(row.metricId, stateIcon(row.state, row.warning, row.icon), row.refreshable, row.group);
        this._title.text = row.title;
        this._value.text = row.value;
        setClass(this._value, 'aqtruncat-strong', ok && !row.warning);
        this._value.opacity = ok && !row.warning ? 255 : DIM_OPACITY;
        this._bar.setFraction(row.hasFraction ? row.fraction : null);
        setText(this._detail, showDetails || !ok || row.warning ? row.detail : '');
        syncLines(this._cells, this._cellLines, row.group ? items : [], () => new GroupCell(this._popup));
        syncLines(this._items, this._itemLines, ok && !row.group ? items : [], () => new ItemLine(this._popup));
        syncLines(this._warnings, this._warningLines, row.warnings.length > 0 ? row.warnings.split('\n') : [],
            () => new WarningLine());
        // With the detail lines hidden, hovering the row shows them.
        this._toolTip = Logic.rowToolTip(ok && !row.warning ? row.detail : '', ok ? items : [], showDetails);
        this.actor.accessible_name = `${row.title}: ${ok ? row.value : row.detail}`;
    }
}

class Section {
    constructor(title) {
        this.actor = new St.BoxLayout({style_class: 'aqtruncat-section', orientation: VERTICAL, x_expand: true});
        this.actor.add_child(label('aqtruncat-section-title', {text: title}));
        this._list = new St.BoxLayout({style_class: 'aqtruncat-list', orientation: VERTICAL, x_expand: true});
        this.actor.add_child(this._list);
        this._rows = new Map();
    }

    // Rows stay, move or go one by one: the scroll position is kept.
    update(rows, create) {
        const wanted = new Set(rows.map(row => row.metricId));
        for (const [id, row] of this._rows) {
            if (!wanted.has(id)) {
                row.actor.destroy();
                this._rows.delete(id);
            }
        }
        rows.forEach((data, index) => {
            let row = this._rows.get(data.metricId);
            if (!row) {
                row = create();
                this._rows.set(data.metricId, row);
                this._list.insert_child_at_index(row.actor, index);
            } else if (this._list.get_child_at_index(index) !== row.actor) {
                this._list.set_child_at_index(row.actor, index);
            }
            row.update(data);
        });
        this.actor.visible = rows.length > 0;
    }
}

export class Popup {
    constructor({client, tooltip, openPreferences, closeMenu}) {
        this.client = client;
        this.tooltip = tooltip;
        this.showDetails = true;
        this._shown = {};
        this._settled = {};
        this._runnerName = '';
        this._message = '';
        this._messageId = 0;

        this.actor = new St.BoxLayout({style_class: 'aqtruncat-popup', orientation: VERTICAL, x_expand: true});

        const header = new St.BoxLayout({style_class: 'aqtruncat-header', x_expand: true});
        header.add_child(label('aqtruncat-heading', {text: 'AQTRunCat', x_expand: true}));
        this._status = label('aqtruncat-status', {opacity: SECONDARY_OPACITY});
        header.add_child(this._status);
        header.add_child(this._button('preferences-other-symbolic', 'Extension preferences', () => {
            closeMenu();
            openPreferences();
        }));
        header.add_child(this._button('emblem-system-symbolic', 'Open AQTRunCat Settings', () => {
            closeMenu();
            this.client.openApplicationSettings();
        }));
        this.actor.add_child(header);

        const list = new St.BoxLayout({style_class: 'aqtruncat-content', orientation: VERTICAL, x_expand: true});
        this._sections = {};
        for (const category of Logic.Categories) {
            this._sections[category] = new Section(SECTION_TITLES[category]);
            list.add_child(this._sections[category].actor);
        }
        this._scroll = new St.ScrollView({
            style_class: 'aqtruncat-scroll',
            hscrollbar_policy: St.PolicyType.NEVER,
            vscrollbar_policy: St.PolicyType.AUTOMATIC,
            x_expand: true,
            y_expand: true,
            child: list,
        });
        this.actor.add_child(this._scroll);

        this._placeholder = new St.BoxLayout({
            style_class: 'aqtruncat-placeholder', orientation: VERTICAL, x_expand: true, visible: false,
        });
        this._placeholderIcon = new St.Icon({
            style_class: 'aqtruncat-placeholder-icon', x_align: Clutter.ActorAlign.CENTER,
        });
        this._placeholderTitle = wrappingLabel('aqtruncat-placeholder-title');
        this._placeholderTitle.opacity = 255;
        this._placeholderText = wrappingLabel('aqtruncat-placeholder-text');
        this._retry = new St.Button({
            style_class: 'button', label: 'Retry', can_focus: true, x_align: Clutter.ActorAlign.CENTER,
        });
        this._retry.connect('clicked', () => this.client.retry());
        for (const child of [this._placeholderIcon, this._placeholderTitle, this._placeholderText, this._retry])
            this._placeholder.add_child(child);
        this.actor.add_child(this._placeholder);

        this._footer = wrappingLabel('aqtruncat-detail');
        this.actor.add_child(this._footer);
    }

    // The actors go with the menu that holds them.
    destroy() {
        if (this._messageId)
            GLib.source_remove(this._messageId);
        this._messageId = 0;
    }

    _button(iconName, name, onClicked) {
        const button = new St.Button({
            style_class: 'aqtruncat-button', can_focus: true, track_hover: true, accessible_name: name,
            child: new St.Icon({icon_name: iconName, style_class: 'aqtruncat-icon'}),
            y_align: Clutter.ActorAlign.CENTER,
        });
        button.connect('clicked', onClicked);
        this.tooltip.attach(button, () => name);
        return button;
    }

    // Keyboard navigation scrolls to the focused row.
    reveal(actor) {
        ensureActorVisibleInScrollView(this._scroll, actor);
    }

    setOptions({builtin, integration, custom, details}) {
        this._shown = {builtin, integration, custom};
        this.showDetails = details;
        this.update();
    }

    setRunnerName(name) {
        this._runnerName = name;
        this.updateHeader();
    }

    // What an icon click asked, briefly in the header (the new values arrive
    // in the list by themselves).
    showMessage(message) {
        this._message = message;
        if (this._messageId)
            GLib.source_remove(this._messageId);
        this._messageId = GLib.timeout_add(GLib.PRIORITY_DEFAULT, MESSAGE_MS, () => {
            this._messageId = 0;
            this._message = '';
            this.updateHeader();
            return GLib.SOURCE_REMOVE;
        });
        this.updateHeader();
    }

    updateHeader() {
        const {client} = this;
        setText(this._status, this._message || (client.connected && this._runnerName
            ? `${this._runnerName} · ${Number(client.runner.fps) || 0} fps` : ''));
    }

    update() {
        const {client} = this;
        // A command running again keeps its last settled state on screen.
        const presented = Logic.settleRefreshes(client.metrics, this._settled);
        this._settled = presented.settled;
        const rows = Logic.metricRows(presented.metrics, this._shown, client.settings);
        for (const category of Logic.Categories) {
            this._sections[category].update(rows.filter(row => row.category === category),
                () => new MetricRow(this));
        }
        this._updatePlaceholder(rows.length);
        this.updateHeader();
        setText(this._footer, client.connected && !client.hasRunnerCatalog
            ? `This AQTRunCat backend (${client.info.version || '?'}) cannot list runners: the panel shows the AQTRunCat icon. Update AQTRunCat to see the runner.`
            : '');
    }

    _updatePlaceholder(count) {
        const {status, statusMessage, connected} = this.client;
        this._scroll.visible = connected && count > 0;
        this._placeholder.visible = !this._scroll.visible;
        if (this._scroll.visible)
            return;
        let icon, title, text = '';
        if (connected) {
            icon = 'view-conceal-symbolic';
            title = 'No metrics to show';
            text = "Every category is hidden or empty. Choose the categories in the extension's preferences.";
        } else if (status === 'connecting') {
            icon = 'content-loading-symbolic';
            title = 'Connecting to AQTRunCat…';
        } else if (status === 'incompatible') {
            icon = 'dialog-error-symbolic';
            title = 'Incompatible AQTRunCat backend';
            text = statusMessage;
        } else {
            icon = 'network-offline-symbolic';
            title = 'AQTRunCat backend not running';
            text = `${statusMessage}\nThe extension keeps retrying; it is started on demand by D-Bus activation (aqtruncatd).`;
        }
        this._placeholderIcon.icon_name = icon;
        setText(this._placeholderTitle, title);
        setText(this._placeholderText, text);
        this._retry.visible = !connected && status !== 'connecting';
    }
}
