// AQTRunCat GNOME extension (3.0.0): GNOME Shell has no tooltips; one label,
// shown next to the hovered actor as the Dash does with its own.

import GLib from 'gi://GLib';
import Pango from 'gi://Pango';
import St from 'gi://St';

import * as Main from 'resource:///org/gnome/shell/ui/main.js';

const DELAY_MS = 500;
const GAP = 6;

export class Tooltip {
    constructor() {
        this._label = new St.Label({style_class: 'aqtruncat-tooltip', visible: false});
        this._label.clutter_text.set({line_wrap: true, ellipsize: Pango.EllipsizeMode.NONE});
        Main.layoutManager.addTopChrome(this._label);
        this._hovered = new Map(); // actor under the pointer → its text()
        this._actor = null;
        this._text = null;
        this._timerId = 0;
    }

    destroy() {
        this._hovered.clear();
        this.hide();
        this._label.destroy();
    }

    // text(): the current text; "" shows nothing. Needs track_hover.
    attach(actor, text) {
        const leave = () => {
            this._hovered.delete(actor);
            this._schedule();
        };
        actor.connect('notify::hover', () => {
            if (!actor.hover) {
                leave();
                return;
            }
            this._hovered.set(actor, text);
            this._schedule();
        });
        actor.connect('notify::mapped', () => {
            if (!actor.mapped)
                leave();
        });
        actor.connect('destroy', leave);
    }

    // Of nested actors under the pointer (an icon in a row), the innermost.
    _schedule() {
        const actors = [...this._hovered.keys()];
        const actor = actors.find(one => !actors.some(other => other !== one && one.contains(other))) ?? null;
        if (actor === this._actor)
            return;
        this.hide();
        if (!actor)
            return;
        this._actor = actor;
        this._text = this._hovered.get(actor);
        this._timerId = GLib.timeout_add(GLib.PRIORITY_DEFAULT, DELAY_MS, () => {
            this._timerId = 0;
            this._label.visible = true;
            this.update();
            return GLib.SOURCE_REMOVE;
        });
    }

    // Follows a text that changed while it is on screen.
    update() {
        if (!this._actor || !this._label.visible)
            return;
        const text = this._text();
        if (!text) {
            this._label.opacity = 0;
            return;
        }
        this._label.text = text;
        this._label.opacity = 255;
        const [x, y] = this._actor.get_transformed_position();
        const [width, height] = this._actor.get_transformed_size();
        const monitor = Main.layoutManager.findMonitorForActor(this._actor);
        if (!monitor)
            return;
        const [, , labelWidth, labelHeight] = this._label.get_preferred_size();
        const left = Math.clamp(x + (width - labelWidth) / 2, monitor.x + GAP,
            Math.max(monitor.x + GAP, monitor.x + monitor.width - labelWidth - GAP));
        let top = y + height + GAP;
        if (top + labelHeight > monitor.y + monitor.height)
            top = y - labelHeight - GAP;
        this._label.set_position(Math.round(left), Math.round(top));
    }

    hide() {
        if (this._timerId)
            GLib.source_remove(this._timerId);
        this._timerId = 0;
        this._actor = null;
        this._text = null;
        this._label.visible = false;
    }
}
