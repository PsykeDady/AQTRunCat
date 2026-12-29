// AQTRunCat GNOME extension (3.0.0): the animated runner, played locally.
//
// The backend sends no frames: GetRunners says which files to load and in
// which order, RunnerChanged the fps it computed from the CPU load. Each
// frame is decoded and coloured once, at the size of the panel in device
// pixels; animating only swaps the actor's content.
//
// Monochrome runners keep their alpha and take the panel's text colour (as
// the Qt tray and the Plasma widget do); colour runners are left as they are.

import Clutter from 'gi://Clutter';
import Cogl from 'gi://Cogl';
import GdkPixbuf from 'gi://GdkPixbuf';
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import GObject from 'gi://GObject';
import St from 'gi://St';

import * as Logic from './logic.js';

const RUNNER_HEIGHT = 20; // logical pixels, in a panel of about 32

export const RunnerView = GObject.registerClass(
class AQTRunCatRunnerView extends St.Bin {
    constructor() {
        super({style_class: 'aqtruncat-runner', y_align: Clutter.ActorAlign.CENTER});
        this._runner = null;
        this._runnerKey = '';
        this._fps = 0;
        this._animating = true;
        this._step = 0;
        this._interval = 0;
        this._timerId = 0;
        this._images = [];   // decoded frames: {pixels, width, height, rowstride}
        this._contents = []; // what is painted
        this._size = '';
        this._color = '';
        this._cancellable = null;

        // No runner (old backend, invalid runner): the application's icon.
        this._fallback = new St.Icon({
            icon_name: 'aqtruncat',
            fallback_icon_name: 'utilities-system-monitor-symbolic',
            style_class: 'system-status-icon',
        });
        this._frame = new St.Widget();
        this.set_child(this._fallback);

        this._themeContext = St.ThemeContext.get_for_stage(global.stage);
        this._themeContext.connectObject('notify::scale-factor', () => this._load(), this);
        this.connect('resource-scale-changed', () => this._load());
        this.connect('style-changed', () => this._paint());
        this.connect('notify::mapped', () => this._updateTimer());
        this.connect('destroy', () => this._onDestroy());
    }

    // Logic.runnerToShow() result, or null.
    setRunner(runner) {
        const key = JSON.stringify(runner);
        if (key === this._runnerKey)
            return;
        this._runnerKey = key;
        this._runner = runner;
        this._step = 0;
        this._size = '';
        this._load();
    }

    setPlayback(fps, animating) {
        this._fps = fps;
        this._animating = animating;
        this._updateTimer();
    }

    async _load() {
        const runner = this._runner;
        const scale = this._themeContext.scale_factor;
        const pixelRatio = scale * Math.ceil(this.get_resource_scale() || 1);
        const height = Math.round(RUNNER_HEIGHT * pixelRatio);
        const size = runner ? `${Math.max(1, Math.round(height * runner.aspect))}x${height}` : '';
        if (runner && size === this._size)
            return;
        this._size = size;
        this._cancellable?.cancel();
        this._cancellable = null;
        if (!runner) {
            this._images = [];
            this._contents = [];
            this.set_child(this._fallback);
            this._updateTimer();
            return;
        }
        const cancellable = this._cancellable = new Gio.Cancellable();
        const width = Number.parseInt(size);
        let images;
        try {
            images = await Promise.all(runner.frames.map(uri => loadFrame(uri, width, height, cancellable)));
        } catch (error) {
            if (cancellable.is_cancelled())
                return;
            console.warn(`AQTRunCat: cannot load the runner "${runner.id}": ${error.message}`);
            this._images = [];
            this._contents = [];
            this.set_child(this._fallback);
            this._updateTimer();
            return;
        }
        if (cancellable.is_cancelled())
            return;
        this._images = images;
        this._color = '';
        this._frame.set_size(Math.round(RUNNER_HEIGHT * runner.aspect * scale), RUNNER_HEIGHT * scale);
        this._paint();
        this.set_child(this._frame);
        this._updateTimer();
    }

    // The frames in the panel's current colour.
    _paint() {
        if (this._images.length === 0 || !this._runner)
            return;
        const color = this.get_theme_node().get_foreground_color();
        const {red, green, blue} = color;
        const key = this._runner.monochrome ? `${red},${green},${blue}` : 'as is';
        if (key === this._color)
            return;
        this._color = key;
        const context = global.stage.context.get_backend().get_cogl_context();
        this._contents = this._images.map(image => {
            let {pixels} = image;
            if (this._runner.monochrome) {
                pixels = pixels.slice();
                for (let i = 0; i + 3 < pixels.length; i += 4) {
                    pixels[i] = red;
                    pixels[i + 1] = green;
                    pixels[i + 2] = blue;
                }
            }
            const content = St.ImageContent.new_with_preferred_size(image.width, image.height);
            content.set_bytes(context, new GLib.Bytes(pixels), Cogl.PixelFormat.RGBA_8888,
                image.width, image.height, image.rowstride);
            return content;
        });
        this._show();
    }

    _show() {
        const {sequence} = this._runner;
        this._frame.set_content(this._contents[sequence[this._step % sequence.length]] ?? null);
    }

    _updateTimer() {
        const running = this._animating && this.mapped && this._contents.length > 0
            && this._runner.sequence.length > 1;
        const interval = running ? Logic.frameInterval(this._fps) : 0;
        if (interval === this._interval)
            return;
        this._interval = interval;
        this._stopTimer();
        if (interval === 0)
            return;
        this._timerId = GLib.timeout_add(GLib.PRIORITY_DEFAULT, interval, () => {
            this._step = (this._step + 1) % this._runner.sequence.length;
            this._show();
            return GLib.SOURCE_CONTINUE;
        });
    }

    _stopTimer() {
        if (this._timerId)
            GLib.source_remove(this._timerId);
        this._timerId = 0;
    }

    _onDestroy() {
        this._stopTimer();
        this._interval = -1;
        this._cancellable?.cancel();
        this._themeContext.disconnectObject(this);
        // Only one of the two is a child.
        for (const actor of [this._fallback, this._frame]) {
            if (!actor.get_parent())
                actor.destroy();
        }
    }
});

function loadFrame(uri, width, height, cancellable) {
    return new Promise((resolve, reject) => {
        Gio.File.new_for_uri(uri).load_contents_async(cancellable, (file, result) => {
            try {
                const [, contents] = file.load_contents_finish(result);
                const stream = Gio.MemoryInputStream.new_from_bytes(new GLib.Bytes(contents));
                let pixbuf = GdkPixbuf.Pixbuf.new_from_stream_at_scale(stream, width, height, false, cancellable);
                if (!pixbuf.has_alpha)
                    pixbuf = pixbuf.add_alpha(false, 0, 0, 0);
                resolve({
                    pixels: pixbuf.read_pixel_bytes().toArray(),
                    width: pixbuf.width,
                    height: pixbuf.height,
                    rowstride: pixbuf.rowstride,
                });
            } catch (error) {
                reject(error);
            }
        });
    });
}
