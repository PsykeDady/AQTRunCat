# AQTRunCat

**A Cute Run Cat for Linux.** A small animated runner lives in your system
tray and runs faster as your CPU gets busier. Click it for a Dashboard of
system metrics; add snapshot- or command-backed Custom Metrics; optionally show
up to three short values right in the tray with the Metrics Bar.

AQTRunCat is a Qt 6 application for Linux, inspired by
[RunCat Neo](https://github.com/runcat-dev/RunCatNeo) for macOS and compatible
with its runner and Custom Metrics formats. It is an independent project, not
affiliated with RunCat Neo. It uses the
standard StatusNotifierItem tray, so it needs no desktop-specific components,
and has native frontends for KDE Plasma 6 (the primary target, on Wayland)
and GNOME Shell.

> **This project is 90% vibecoded and 100% PsykeDady.** Ideas and direction are
> human; most of the code was written with the support of AI tools.

**Version 3.0.0** brings AQTRunCat to **GNOME**: a GNOME Shell 51 extension
shows the runner in the top bar and the same information as the KDE Plasma
widget, without a tray or other extensions. The installer adds it when it
finds GNOME; see [GNOME Shell extension](#gnome-shell-extension). **Version 3.0.1** adds
**Sinty OS**: the tray runner changes colour with the Sinty panel, and a native
item for [Cutefish's menu bar](#cutefish-menu-bar-item). **Version 3.1.0** adds **KDE Linux**, also with
Tokamak: the installer recognises the immutable system and points to
`--local`; the Dashboard now opens as wide as its contents need.

![Runner and Metrics Bar in the Plasma tray](docs/metrics-bar/metrics-bar-basic.png)

![Settings and Dashboard](docs/desktop-compatibility/windows-100.png)

## Features

- **CPU-driven runner**: 10 FPS when idle, up to 40 FPS at full load (or the
  reverse with "Slow down under load"). Monochrome runners follow the panel
  text colour in light and dark themes.
- **Runners**: Cat (default), Coffee, Walking Goose, Party Parrot, Engine and
  Rickroll are built in; import any
  [RunCat Runner Gallery](https://github.com/runcat-dev/RunnerGallery) ZIP.
- **Dashboard**: CPU usage and temperature, memory, swap, network, Root/Home storage and disk
  activity, read directly from `/proc`, `/sys` and `statvfs`; uptime, every
  GPU (utilization, memory, temperature where the driver reports them), game
  FPS from MangoHud's log, available package and Flatpak updates, kernel and
  distribution.
- **Custom Metrics**: keep using RunCat Neo-compatible JSON snapshots, or let
  AQTRunCat periodically run an explicitly configured executable.
- **Integrations**: Claude Code plan usage (current 5-hour session and
  current week, as on Claude Code's `/usage` screen) and Codex usage limits
  (as on Codex's `/status`), each switched on in Settings.
- **Hover information**: rest the pointer on the runner (tray or Plasma
  widget) to see CPU, RAM and swap without opening the Dashboard.
- **Metrics Bar** (off by default): up to 3 compact values, built-in or
  custom, as extra tray icons next to the runner.
- **Settings** window available independently with `aqtruncat settings`, in
  the application menu, from the tray, or from the Plasma widget. Its login
  option starts the Qt Tray Plugin.
- **Backend and API**: the metrics run once per session in a small background
  service (`aqtruncatd`) that the tray, the `aqtruncatctl` command line and
  other programs share through a documented D-Bus API.
- **KDE Plasma 6 widget**: the same runner and metrics as a native Plasma
  widget (Plasmoid) for panels and the desktop, with a Plasma popup; it can
  replace the tray icon or sit next to it.
- **GNOME Shell extension**: the same runner, tooltip and popup in GNOME's top
  bar, where there is no tray.

## Supported systems

| Distribution | Status | Tested |
|---|---|---|
| Arch Linux | supported: package (PKGBUILD) or installer | build, tests and package; tray and widget in a real KDE Plasma 6 Wayland session |
| Fedora 45 (GNOME 51) | supported: RPM or installer | build, tests and package; GNOME extension on the desktop |
| Fedora 44 | supported: RPM or installer | build, tests and package, in a container |
| Linux Mint (Cinnamon) | supported on releases with a recent enough Qt: installer | tray, panel colour and Dashboard on the desktop |
| Ubuntu 26.04 LTS | supported: `.deb` or installer | build, tests and package, in a container; Ubuntu's GNOME desktop also tested by hand |
| Debian 13 | supported: `.deb` or installer | build, tests and package, in a container |
| Sinty OS (Sinty Desktop) | works since 3.0.1: experimental AppImage | tray, panel colour and Dashboard in a virtual machine, with a test AppImage |
| KDE Linux, also with Tokamak (immutable) | supported since 3.1.0: installer with `--local` only | build and tests; tray and widget on the desktop, with Tokamak |
| ArchDroid (Arch Linux ARM on Android, PRoot) | compatible since 2.3.5 with fewer metrics | build, tests and installer; tray in the tablet's Plasma session not verified |
| Ubuntu 24.04 LTS | **not supported** (Qt 6.4, see below) | configuration stops, as expected |

| Desktop | How AQTRunCat appears | Tested on |
|---|---|---|
| KDE Plasma 6 (Wayland) | tray and native widget | Arch Linux, KDE Linux with Tokamak |
| GNOME Shell 51 | its own extension | Fedora 45 |
| Ubuntu's GNOME desktop | the extension on GNOME Shell 51, otherwise the tray through an AppIndicator extension | Ubuntu |
| Cinnamon | tray, in the panel theme's text colour | Linux Mint |
| Sinty Desktop | tray, recoloured by the panel itself | Sinty OS (virtual machine) |
| waybar, stalonetray (X11) | tray, with limitations | nested or virtual sessions |
| XFCE, LXQt, Plasma on X11 | tray expected to work | not tested |

| Fedora, GNOME | Linux Mint, Cinnamon |
|---|---|
| ![AQTRunCat popup in the GNOME top bar on Fedora](docs/images/fedora_gnome.png) | ![AQTRunCat in the Cinnamon tray on Linux Mint](docs/images/cinnamon_mint.png) |

On Sinty OS the runner follows the panel: dark over a bright wallpaper, white
on the black panel of a maximized window.

| Sinty OS, desktop | Sinty OS, maximized window |
|---|---|
| ![Dark runner over a bright wallpaper on Sinty OS](docs/images/sinty_desktop.png) | ![White runner on the black panel on Sinty OS](docs/images/sinty_fullscreen.png) |

On KDE Linux with Tokamak, installed with `--local`: the tray runner and the
native Plasma widget, in the panel or on the desktop.

| Tray, pointer on the runner | Plasma widget in the panel |
|---|---|
| ![Tray tooltip with CPU, RAM and swap on KDE Linux](docs/images/tokamak/tokamak_popup_qt6_overview.png) | ![Plasma widget popup on KDE Linux](docs/images/tokamak/tokamak_plasma_widget_open.png) |

![Dashboard of the tray application on KDE Linux](docs/images/tokamak/tokamak_dashboard_qt6.png)

| Adding the widget | Widget on the desktop |
|---|---|
| ![AQTRunCat in Plasma's widget list on KDE Linux](docs/images/tokamak/tokamak_plasma_widget_add.png) | ![Plasma widget on the desktop and in the panel on KDE Linux](docs/images/tokamak/tokamak_plasma_widget_on_desktop.png) |

KDE Plasma 6 Wayland is the reference. Trays implementing
StatusNotifierItem/AppIndicator and classic X11 trays work with the
limitations listed [below](#known-limitations). GNOME has
no tray: there AQTRunCat is shown by its own extension, on GNOME Shell 51;
on other GNOME versions the tray application runs but is not visible without
an AppIndicator extension.

> [!WARNING]
> **Ubuntu 24.04 LTS is not supported.** It ships Qt 6.4.2, while AQTRunCat
> requires **Qt 6.5 or newer**; CMake stops with "Could not find a
> configuration file for package Qt6 that is compatible with requested version
> 6.5" and the installer reports the same. Qt 6.5 is the oldest Qt 6
> long-term-support release AQTRunCat builds and tests against. Use Ubuntu
> 26.04 LTS or newer, or another distribution with Qt ≥ 6.5.

## Install

### With the installer (any supported distribution)

From the source tree, as your normal user:

```bash
./install.sh            # system-wide into /usr/local, start the Qt Tray Plugin at login
./install.sh --local    # only for you, no root: ~/.local/bin, ~/.local/share
```

On **KDE Linux** (also with Tokamak) use `--local`: `/usr` is read-only, so a
system-wide install is impossible. The installer recognises it, and any other
prefix on a read-only file system, and stops before building.

The installer checks the build requirements (and prints the exact package
command for Arch, Fedora or Debian/Ubuntu if something is missing), builds a
Release binary from scratch in `~/.cache/aqtruncat/install-build` (emptied
first and kept afterwards) and installs it. A full build takes a minute or
two, longer on machines with few cores or little memory; to install that same build again without compiling, use `--no-build`
(it is refused, and nothing is installed, if the build is missing, from
another source tree, not Release, or older than the sources). A system-wide install
uses `sudo` only to copy the files; `--local` never uses it. If `sudo` refuses
after the build (for example an expired password), the installer asks whether
to retry (after you fix it, e.g. with `passwd` in another terminal) instead of
starting over; answering N changes nothing, and `--no-build` installs the
kept build later. Running it again
updates the installation in place.

| Option | Meaning |
|---|---|
| *(none)* | install system-wide (`--prefix=DIR`, default `/usr/local`) |
| `--local` | install for the current user (XDG directories, no root) |
| `-A`, `--autostart=true` | start the Qt Tray Plugin at login (**the default**) |
| `-na`, `--autostart=false` | do not start the Qt Tray Plugin at login |
| `-U`, `--uninstall` | uninstall (add `--local` for a local installation) |
| `--plasmoid` / `--no-plasmoid` | install the KDE Plasma 6 widget even outside Plasma (fails, with the packages to install, if Plasma 6's QML modules are missing) / never install it; by default it is installed when Plasma 6 is found |
| `--restart-plasma` / `--no-restart-plasma` | after updating an installed widget while Plasma runs: restart Plasma so that it loads the new version / leave Plasma alone; by default the installer asks on a terminal (N) and does not restart without one |
| `--cutefish` / `--no-cutefish` | install the native item for Cutefish's menu bar (fails without `cutefish-toolkit`) / never install it; by default it is installed when the toolkit is found |
| `--gnome-extension` / `--no-gnome-extension` | install the GNOME Shell extension (fails without a supported GNOME Shell) / never install it; by default it is installed when GNOME Shell 51 is found |
| `--no-build` | install the existing build in `~/.cache/aqtruncat/install-build` without compiling (must be up to date); if it is another AQTRunCat version than the sources, you are asked whether to install that previous version (y) or build the new one (N, default) |
| `--dry-run` | show what would happen (every run starts with a summary of the effective options) |
| `-h`, `--help` | full help |

**Start AQTRunCat Tray Plugin automatically on login** is a per-user preference, also for a system-wide install: it is
the XDG entry `~/.config/autostart/aqtruncat.desktop`, the same one the
Settings window and `aqtruncat autostart enable|disable` manage.
It starts the Qt Tray Plugin (`aqtruncat`); the backend (`aqtruncatd`) starts
on demand through D-Bus and remains running after Settings closes. Plasma
manages the native widget separately.

Uninstalling removes exactly the files the installer recorded, plus your
autostart entry if it starts that installation. **Your settings
(`~/.config/AQTRunCat`), user runners and Custom Metrics
(`~/.local/share/AQTRunCat`) are always kept.**

```bash
./install.sh --local -U        # remove the --local installation
./install.sh -U                # remove the system-wide installation
```

If `~/.local/bin` is not in your `PATH`, the installer says so; the menu
entry and autostart use the full path, and your shell files are never edited.

**A running AQTRunCat is closed first.** Before an update replaces files, or
an uninstall removes them, the installer sends SIGTERM (the same clean exit as
*Quit AQTRunCat*) to your AQTRunCat processes whose executable is exactly that
installation's `bin/aqtruncat` (tray) or `bin/aqtruncatd` (backend), and
waits up to 10 seconds. Nothing is matched
by name, so Claude Code, other programs and an AQTRunCat started from another
location are never touched. If it does not exit in time, the installer stops
with an error and changes nothing; it never kills it. The build, the checks
and the `sudo` password all come before this step, so a failed build leaves
your running AQTRunCat alone. It is not restarted afterwards: start it again
from the menu. `--dry-run` shows which process would be closed. With `sudo`,
other users' instances of a system-wide installation are reported but not
stopped.

### As a distribution package

Recipes for native packages are in [`packaging/`](packaging/):

| Format | Build |
|---|---|
| Arch (`PKGBUILD`) | `packaging/make-source-tarball.sh packaging/arch && cd packaging/arch && makepkg -si` |
| Fedora (RPM) | `packaging/make-source-tarball.sh ~/rpmbuild/SOURCES && rpmbuild -ba packaging/rpm/aqtruncat.spec` |
| Debian/Ubuntu (`.deb`) | extract the source tarball, copy `packaging/debian` to `debian/`, run `dpkg-buildpackage -us -uc -b` |

`packaging/build-package.sh deb|rpm|arch|appimage OUTPUT_DIR` does all of it,
tests included, in a disposable container (the command is at the top of the
script). GitHub Actions runs it for every push to `main` and attaches the
packages to the run; a version tag also prepares a draft release.

The **AppImage** is experimental and meant for systems without a package,
such as Sinty OS. Started from it, "start at login" and the Claude Code and
Codex integrations record a temporary path that is gone at the next start:
do not enable them there. Flatpak is not provided; the reasons are in
[docs/installation-and-packaging.md](docs/installation-and-packaging.md).

### Build manually

Requirements: CMake ≥ 3.21, a C++20 compiler, Qt ≥ 6.5 (Core, DBus, Widgets;
Test for the test suite), libarchive ≥ 3.0, and an installed font.

| Distribution | Development packages |
|---|---|
| Arch Linux | `cmake ninja gcc qt6-base qt6-wayland libarchive` |
| Fedora | `cmake ninja-build gcc-c++ qt6-qtbase-devel qt6-qtwayland libarchive-devel` |
| Debian 13 / Ubuntu 26.04 | `cmake ninja-build g++ qt6-base-dev qt6-wayland libarchive-dev libgl-dev` |

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build
cmake --install build            # honours CMAKE_INSTALL_PREFIX and DESTDIR
```

`-DBUILD_TESTING=OFF` skips the tests. At run time AQTRunCat needs the Qt 6
libraries, libarchive, a D-Bus session bus (every Linux desktop session has
one) and, for native Wayland windows, the Qt Wayland plugin (`qt6-wayland` /
`qt6-qtwayland`); without it Qt uses XWayland. The test suite also needs
`dbus-run-session` (package `dbus`).

## Using AQTRunCat

Start it from the application menu or with `aqtruncat`. Left-click the
runner to show or hide the Dashboard; right-click for Settings and Quit.
Rest the pointer on the runner for a short summary:

```text
AQTRunCat — Cat
CPU: 18.4 %
RAM: 46.5 % · 7.2 GiB / 15.5 GiB used
Swap: 2.4 % · 300.0 MiB / 12.0 GiB
```

The values are the ones the backend already measures (nothing extra is
sampled for the tooltip); a value that is not there yet says "waiting for
data" (or "unavailable", "error") instead of a number, there is no Swap line
without swap, and "Backend not running" replaces the values when the backend
is gone.

```bash
aqtruncat                       # start the tray runner
aqtruncat runner list           # bundled and user runners
aqtruncat runner import beagle-frames.zip
aqtruncat metrics --watch       # metrics on the terminal
aqtruncat settings              # standalone Settings (also in the app menu)
aqtruncat autostart status      # enable | disable | status
aqtruncat -v                    # version (also aqtruncatd, aqtruncatctl, adapters)
```

### Backend and command line

The tray application is a client: the metrics, Custom Metrics, the Claude
Code and Codex integrations, the runner speed and the settings live in the
backend `aqtruncatd`. It starts automatically when the tray (or any other
client) needs it, runs once per session, and keeps running until you log out,
also when the tray is closed. `aqtruncatctl` reads and controls the same
backend from a terminal or a script:

```bash
aqtruncatctl status                          # backend, runner, integrations
aqtruncatctl settings open                   # open or raise AQTRunCat Settings
aqtruncatctl metrics                         # every metric, human-readable
aqtruncatctl --json metrics cpu memory       # the API's JSON, for scripts
aqtruncatctl watch                           # follow changes (Ctrl+C)
aqtruncatctl settings set speedMode slow-down
aqtruncatctl integration enable codex
aqtruncatctl custom reload                   # re-read the Custom Metrics files
aqtruncatctl custom refresh ~/.local/share/AQTRunCat/metrics/dice/metric.json  # sample now
```

`aqtruncatctl --missing-deps` (also Settings › Dependency Advisor) lists the
optional software that your enabled features need and do not find, with the
install command when it is known. It works offline and never installs
anything; a Custom Metric can declare its own needs, see
[docs/dependency-advisor.md](docs/dependency-advisor.md).

Exit status: 0 success, 1 backend failure, 2 invalid command line, 3 backend
unavailable, 4 request rejected. The D-Bus API
(`io.github.psykedady.AQTRunCat1` on the session bus), its JSON schema and a
small Python client are documented in
[docs/backend-dbus-api-cli.md](docs/backend-dbus-api-cli.md).

### KDE Plasma widget

When KDE Plasma 6 is found, the installer also installs the AQTRunCat widget
(`share/plasma/plasmoids/io.github.psykedady.aqtruncat`; native packages
ship it too). Installing it does not put it anywhere: right-click a panel or
the desktop, choose **Add or Manage Widgets…**, search for **AQTRunCat** and
drag it where you want it. The installer never edits your panels. A widget
already on a panel keeps running the previous version until Plasma starts
again: when an update replaces an installed widget while your Plasma is
running, the installer asks (on a terminal) whether to restart Plasma now
(`--restart-plasma` / `--no-restart-plasma` answer without asking; the
default is no). Panels and the desktop disappear meanwhile, up to about a
minute; open windows are not affected, and the installer waits until Plasma
is back. To do it yourself: `systemctl --user restart plasma-plasmashell`
(if Plasma stays down: `systemctl --user start plasma-plasmashell`).
Removing and re-adding the widget is not enough: the running Plasma keeps
the code it loaded first.

In a panel the widget shows the runner, sized to the panel (horizontal or
vertical) and coloured like the theme's text. Hovering it shows Plasma's
tooltip with the runner and the same CPU/RAM/swap summary as the tray (the
widget follows the metrics only while the tooltip or the popup can show
them); a click opens a Plasma popup with the System metrics, the Claude Code and Codex integrations and your
Custom Metrics. Its configuration has two pages: **AQTRunCat** changes the
shared settings (runner, speed, network, integrations, Custom Metrics files;
the same ones as the tray's Settings and `aqtruncatctl`), **Appearance** has
the widget's own options. With **Detail lines** off (Appearance), hovering a metric
in the popup shows its details. The widget is a client of the same backend: it
works without the tray, next to it, or in several copies, and nothing is
sampled twice. Details:
[docs/plasma-widget.md](docs/plasma-widget.md).

### Cutefish menu bar item

On [Cutefish](https://github.com/cutefishos) the installer also builds a native
item for the menu bar, drawn with Cutefish's own toolkit. It shows what the tray
shows: the runner and, when the Metrics Bar is on, the metrics chosen for it. Turn it on in **AQTRunCat Settings > Cutefish**: it takes the place of
the tray icon while the tray application runs, and the icon comes back when it
is off or cannot run. Click it for a panel of metrics, right-click it for the
menu. From a terminal:

```sh
aqtruncatctl settings set cutefishBarEnabled true
```

Details (in Italian): [docs/cutefish-item.md](docs/cutefish-item.md).

### GNOME Shell extension

![Runner and popup in the GNOME top bar](docs/gnome-extension/popup.png)

When GNOME Shell 51 is found, the installer also installs the extension
`aqtruncat@psykedady.github.io` (native packages ship it too). It does not
turn it on: open **AQTRunCat Settings**, press **Enable Extension**, then **log
out and in again** (GNOME looks for new extensions only at login). The *GNOME
Extension* section, shown only on GNOME, says what is left to do and also
disables the extension; once GNOME has loaded it, both take effect at once.
From a terminal, after the new login:

```bash
gnome-extensions enable aqtruncat@psykedady.github.io
```

It shows what the Plasma widget shows: the runner in the top bar, the
CPU/RAM/swap summary on hover, and a popup with the system metrics, the
Claude Code and Codex integrations and your Custom Metrics, where clicking an
icon refreshes it. Its preferences have two pages: **Extension** (animation,
categories, detail lines) and **AQTRunCat** (the settings shared with every
other frontend). The tray application is not needed on GNOME: install with
`-na` to keep it from starting at login. After an update, GNOME uses the new
version from the next login. Details:
[docs/gnome-extension.md](docs/gnome-extension.md).

### Runners

Bundled runners (id in parentheses, for `aqtruncat run --runner ID` and the
`runnerId` setting):

| Runner | Frames | Size | Origin |
|---|---|---|---|
| Cat (`cat`, default) | 5 | 56×36 | RunCat Neo, Apache-2.0 |
| Coffee (`coffee`) | 10 | 38×36 | RunCat Neo, Apache-2.0 |
| Walking Goose (`walkinggoose`) | 6 | 24×36 | a walking-goose GIF from Tenor, as a monochrome outline |
| Party Parrot (`partyparrot`) | 10 | 50×36 | the Party Parrot meme GIF from Tenor, as a monochrome outline |
| Engine (`engine`) | 10 | 83×36 | RunCat Neo, Apache-2.0 |
| Rickroll (`rickroll`) | 31 | 33×36 | Rick Astley in "Never Gonna Give You Up", from a Rickroll meme GIF, as a monochrome stencil |

All six follow the panel's text colour and the CPU-driven speed. Walking
Goose, Party Parrot and Rickroll come from internet GIFs whose original
authors and license could not be verified; they are included by the
maintainer's decision and no license is claimed for them (see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)). Engine is wide: in a
square tray slot it is drawn small (about 22×10 px on Plasma).

Import a Runner Gallery `*-frames.zip` with
`aqtruncat runner import FILE.zip` (validated and extracted safely; nothing is
installed if anything is wrong) or put a folder of PNG frames into
`~/.local/share/AQTRunCat/runners/<id>/`. Choose the runner in Settings.

### Custom Metrics

AQTRunCat supports two source types. Existing RunCat Neo-compatible snapshot
files remain unchanged: register one in Settings, or drop it into
`~/.local/share/AQTRunCat/metrics/` to have it discovered:

```json
{
  "title": "Claude Code",
  "symbol": "staroflife",
  "metricsBarValue": "5.4%",
  "metrics": [ { "title": "Context", "formattedValue": "5.4%", "normalizedValue": 0.054 } ],
  "lastUpdatedDate": "2026-06-05T04:50:40Z"
}
```

The Claude Code object above is only an example of the snapshot format that
an external producer writes; it is not how the Claude Code metric works (see
[Claude Code metric](#claude-code-metric) below).

Metrics may also be organised in nested collection directories, for example
`metrics/ExampleMetrics/temperature/metric.json`. A directory without its own
`metric.json` is only a container. A directory with `metric.json` is a metric
package; its subdirectories become child metrics only when it explicitly uses
`"source": {"type": "group"}`.

Ready-to-run examples, including dice metrics and intentionally broken cases
for testing warnings and errors, are available in the separate
[AQTRunCat Custom Metrics](https://github.com/PsykeDady/AQTRunCat_CustomMetrics)
repository. Its README explains how to install the collection under
`metrics/ExampleMetrics` without replacing the built-in integrations.

Files are watched: updates (including atomic replace) appear immediately,
and a broken or missing file only affects its own card. To re-read the whole
configuration on demand — for example after copying a new group package or
editing several files — press **Reload Custom Metrics** in Settings (or in
the Plasma widget's configuration), or run `aqtruncatctl custom reload`.
Added, changed and removed metrics and groups are applied without a restart;
unchanged commands keep running with their current values; if a directory
cannot be read, nothing changes and the reason is shown.

To sample a command metric now instead of waiting for its interval (since
2.1.7), click its icon in the Dashboard or in the Plasma widget's popup; a
group's icon refreshes all its enabled metrics. In the Metrics Bar, middle-
click the item or choose **Refresh Now** in its menu (a left click still
opens the Dashboard); from a terminal, `aqtruncatctl custom refresh FILE`.
The backend runs it with its usual command, timeout and limits: a metric
that is already running is never started twice, and its next periodic run
follows its interval from this one.

A command-backed metric uses an explicit executable and argument array—never
an implicit shell—and reads one UTF-8 scalar line from standard output:

```json
{
  "id": "example-temperature",
  "title": "Temperature",
  "symbol": { "type": "file", "value": "./icons/temperature.svg" },
  "source": {
    "type": "command",
    "executable": "./read-temperature",
    "arguments": [],
    "intervalSeconds": 5,
    "timeoutSeconds": 3
  },
  "display": { "suffix": " °C" }
}
```

Put this at, for example,
`~/.local/share/AQTRunCat/metrics/temperature/metric.json`; the relative
executable and icon are resolved from that package directory. Commands run as
the AQTRunCat user, without privilege escalation. See
[docs/custom-metrics-commands.md](docs/custom-metrics-commands.md) for the complete
schema, limits, states and security model. A command may also print a whole
snapshot object (`"output": "snapshot"`) to show several values in one card,
and exit with status 69 to report that its data source is absent
(Unavailable rather than Error). Anything else that goes wrong — another
non-zero exit status, a missing or non-executable program, a timeout, output
that is not valid — is an error: since 2.1.3 the Dashboard, the Metrics Bar
(`!`), the Plasma widget and Settings show it as a warning with its reason
(the exit status and the first line the command wrote on standard error)
instead of a value, and the next successful run clears it.

Several command metrics can share one configuration as a **group** (since
2.1.5): a package whose `metric.json` has `"source": {"type": "group", ...}`
holds the program, schedule, icon and display options; each subdirectory
with its own `metric.json` is a child that inherits all of it and overrides
what it declares (for example its title and `arguments`). The group itself
never runs; each child runs on its own schedule, with its own value and
errors. The Dashboard and the Plasma widget show a group as one compact card
(`🎲 Dice Metrics — D6 4  D20 17  D100 73`), Settings as a tree where
groups and children are switched on and off. A complete example is in
[docs/custom-metrics-commands.md](docs/custom-metrics-commands.md) §11.

A Custom Metric with a normalized value (from `display.normalizedRange`, or
a snapshot item's `normalizedValue`) gets a progress bar in the Dashboard and
the Plasma widget; `"display": { "showBar": false }` (since 2.1.4) hides it
and keeps the value, icon, title and status. There is no editor for it in
Settings: add it to the file.

Any Custom Metric file may carry `"enabled": false` (since 2.1.2; missing
means enabled). A disabled metric is never run and is not shown in the
Dashboard, the Metrics Bar or the Plasma widget; Settings (and the widget's
configuration) still list it, with a checkbox that writes the flag into the
file — changing nothing else in it — and applies it at once. A Metrics Bar
selection is kept while the metric is off.

### Claude Code usage (Integrations)

AQTRunCat officially supports Claude Code. In **Settings → Integrations**
tick *Show Claude Code usage*: the Dashboard gets a **Claude Code** card with
the two plan-usage indicators of Claude Code's `/usage` screen, each with its
own progress bar and reset time (in your time zone):

- **Current session (5h)** – how much of the rolling 5-hour usage window is
  used, e.g. `31% used`, *Resets at 13:30*;
- **Current week (all models)** – the 7-day window, e.g. `11% used`,
  *Resets Oct 23, 20:00*.

Where the data comes from:

- **Without any change to Claude Code** AQTRunCat reads the usage that
  Claude Code itself saved the last time `/usage` was opened (in
  `~/.claude.json`). It is exactly what `/usage` showed, but it only changes
  when you open `/usage` again, so an older value says *as of HH:MM*, a value
  from before its window's reset is not shown at all, and a weekly value is
  dropped after a day.
- **Automatic refresh** (optional, asks for confirmation): when the usage
  shown is older than 5 minutes (configurable from a terminal), or when you
  click the metric, AQTRunCat runs
  `claude -p /usage --output-format json --no-session-persistence --strict-mcp-config`.
  Claude Code runs `/usage` locally — no prompt, no tokens — and refreshes
  the saved usage, exactly as if you had opened `/usage`. Should a Claude
  Code version ever send it to the model instead, automatic refresh stops
  by itself and says so.
- **Live updates** (optional, a second checkbox): Claude Code reports usage
  after every response, but only to a *status line* command. Turning this on
  sets `"statusLine"` in `~/.claude/settings.json` – after asking you, and
  changing nothing else in that file – to AQTRunCat's small status-line
  helper, which stores the two percentages and reset times and then runs
  your own status line, if you had one, with the same input. Turning it off
  (or disabling the integration) puts your previous `statusLine` back
  exactly. While any status line is configured, Claude Code shows fewer
  keyboard hints in its footer.

The card appears in the Dashboard's **Integrations** section, separate from
your own Custom Metrics (empty sections are not shown). Nothing is sent
anywhere by AQTRunCat (with automatic refresh, Claude Code itself fetches
your usage, as `/usage` does), no prompts or tokens are used and no
credentials are read; unavailable data is shown as such, never as 0%. Optionally the card can
also show the context window of the most recently active Claude Code session
(a different thing: how full that conversation's context is). The quotas are
not added to the Metrics Bar by themselves; pick *Claude Code — Current
session (5h)* and/or *Claude Code — Current week (all models)* there.

The same switches exist on the command line, and both always show the same
state:

```bash
aqtruncat-claude-metric enable [--context [--cwd DIR]]
aqtruncat-claude-metric auto-refresh on|off [--refresh-minutes N]
aqtruncat-claude-metric live-updates on|off
aqtruncat-claude-metric status
aqtruncat-claude-metric disable      # also turns live updates off
aqtruncat-claude-metric upgrade      # done by install.sh after an update
```

Claude Code is not required to install or run AQTRunCat. Details, sources,
exact semantics and limitations:
[docs/integration-claude-code.md](docs/integration-claude-code.md).

### Codex usage (Integrations)

In **Settings → Integrations** tick *Show Codex usage*: the Dashboard's
Integrations section gets a **Codex** card with one progress bar per usage
window Codex reports, labelled from its real length — usually **5h limit**
and **Weekly limit** — with the percentage used, what is left and the reset
time in your time zone (e.g. `12% used`, *88% left · Resets at 14:00*).

- **Without live updates** AQTRunCat reads the limits Codex records in its
  own session files (`~/.codex/sessions/`) while you use it: offline, no
  Codex process, but they only change while Codex is working. Older values
  say *as of HH:MM*; after a window's reset they are not shown at all.
- **Live updates** (optional, asks for confirmation): every 5 minutes
  (configurable from a terminal; a click on the metric asks at once)
  AQTRunCat starts `codex app-server` and asks it for your current limits
  (`account/rateLimits/read`). Codex contacts OpenAI with its own login; no
  prompt is sent, no usage is consumed and nothing in your Codex
  configuration is changed. The newer of the two sources wins per window.

AQTRunCat never reads Codex credentials or conversation contents and never
shows missing data as 0%. Pick *Codex — 5h limit* / *Codex — Weekly limit*
in the Metrics Bar list if wanted (shown as `cx5h` / `cx7d`, distinct from
Claude Code's `5h` / `7d`). The same switches on the command line:

```bash
aqtruncat-codex-metric enable [--live]
aqtruncat-codex-metric live-updates on|off [--refresh-minutes N]
aqtruncat-codex-metric status
aqtruncat-codex-metric disable
aqtruncat-codex-metric upgrade      # done by install.sh after an update
```

Codex is not required to install or run AQTRunCat. Details:
[docs/integration-codex.md](docs/integration-codex.md).

### Built-in system metrics

Besides CPU, memory, network and storage, AQTRunCat shows:

- **Uptime** since boot (from `/proc/uptime`).
- **GPU**: every GPU on its own, with utilization, video memory and
  temperature where the driver reports them (AMD `amdgpu`; Intel `i915`/`xe`
  as *activity*, the time out of the RC6 power-saving state; NVIDIA through
  the NVML library of its own driver, if installed). A field the driver does
  not report shows `N/A` with the reason, never `0`; a sleeping laptop GPU
  is not woken up to read it. Settings › Built-in Metrics chooses the GPU of
  the Metrics Bar (automatic: the discrete one first).
- **FPS** of a game, read from the CSV log that
  [MangoHud](https://github.com/flightlessmango/MangoHud) writes while it
  logs: set `output_folder` (and `log_interval=100`) in
  `~/.config/MangoHud/MangoHud.conf` and start logging (`Shift_L+F2` or
  `autostart_log`). AQTRunCat never injects anything into games; without a
  MangoHud log it says why there is no FPS.
- **Package updates** (`checkupdates` on Arch and compatible derivatives;
  apt or dnf elsewhere) and
  **Flatpak updates**: counts from read-only checks, once an hour by default
  (Settings or `aqtruncatctl settings set updatesIntervalMinutes …`, `0` =
  off). By default only the metadata your system has already downloaded is
  used, so there is no network access; on Arch this is `checkupdates
  --nosync` against its private cached database. *Download fresh package
  metadata* is opt-in and syncs only that private database; if its cache has
  not been initialized yet, the check reports an error until a refresh is
  allowed. Arch requires
  `pacman-contrib`; if missing the metric is unavailable (install with
  `sudo pacman -S pacman-contrib`). AUR updates are not included. Apt cannot
  refresh without root. Nothing is ever installed and root is never asked for.
- **Kernel** and **distribution** (from `uname` and `/etc/os-release`, read
  as data).

Details: [docs/additional-built-in-metrics.md](docs/additional-built-in-metrics.md).

### Metrics Bar

Enable it in Settings and choose up to **three** metrics (CPU, memory, swap,
network down/up, Root/Home storage, disk read/write, uptime, GPU
utilization/memory/temperature, FPS, package or Flatpak updates, a Custom Metric with
a `metricsBarValue`, or a single value of a multi-value metric such as the
Claude Code 5-hour or weekly usage, shown as `5h`/`7d` over the percentage).
Each one is a small tray icon next to the runner; hover it for the full value
and its details (for example the logical CPUs, the available memory, the
counted network interfaces, the GPU's driver, the package manager and the
last successful update check).
The runner itself is always there and is not counted.

## Known limitations

- Tray icons are square on Plasma: runners wider than about 2:1 look small,
  and a Metrics Bar icon fits about four characters (the tooltip has the rest).
- All AQTRunCat tray icons share one identity, so the tray's own per-icon
  visibility settings apply to all of them; their order is decided by the
  tray (it can change after the tray service restarts).
- On Cinnamon the tray text colour is the panel's own, read from the active
  Cinnamon theme. On other non-KDE desktops it follows the reported light/dark
  scheme, but trays whose panel colour differs from that scheme (for example
  GNOME's always-dark top bar) can show low contrast.
- On Sinty Desktop the panel recolours monochrome runners, but not the Metrics
  Bar: its values are always white, hard to read over a bright wallpaper.
- Wayland does not let applications position windows next to the tray; the
  Dashboard and Settings are normal windows placed by the compositor.
- The backend `aqtruncatd` stays until you log out, even with no client
  (about 20 MB). Right after a first installation, `aqtruncatctl` may report
  the backend as not running until the tray has started it once or you log in
  again, if the session bus did not reload its service files.
- Game FPS needs MangoHud logging to a file; Intel GPUs show activity
  (time out of RC6), not per-engine utilization; update counts are only as
  fresh as the package metadata (an "out of date" note says so).
- On KDE Linux, updates of the system image are not counted: only pacman, APT
  and DNF packages and Flatpak are.
- The Plasma widget starts the backend only through D-Bus activation. Its
  popup opens the shared AQTRunCat Settings window; the separate Plasma
  Configure action still edits widget-only options. The Qt Tray Plugin login
  preference and Metrics Bar/Dashboard settings are shared app settings.

Details: [docs/desktop-compatibility.md](docs/desktop-compatibility.md).

## License and attribution

AQTRunCat is licensed under the [Apache License 2.0](LICENSE). The bundled
Cat and Coffee runner frames come unmodified from
[RunCat Neo](https://github.com/runcat-dev/RunCatNeo) (Apache-2.0, © Kyome22); see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The RunCat
and RunCat Neo names and icon are not used as AQTRunCat branding; the
AQTRunCat icon is original artwork.

## Documentation

- [docs/README.md](docs/README.md): technical documentation by topic
  (architecture, backend and D-Bus API, runners, metrics, Custom Metrics,
  integrations, Dashboard, Settings, Metrics Bar, hover information, Plasma
  widget, desktop compatibility, installation and packaging) and the
  normative feature reference
- [requirements.md](requirements.md): the v2 roadmap (Custom Metrics v3,
  standalone Settings)
- [`tools/`](tools/): diagnostic scripts for developers (not needed by users)
