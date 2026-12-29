#!/usr/bin/env bash
# 3.0.0: the GNOME extension in a real GNOME Shell, headless and isolated: its
# own home, runtime directory and D-Bus session bus (this script must run
# inside dbus-run-session, see tests/CMakeLists.txt); never the user's session.
# Usage: test_shell.sh EXTENSION_DIR AQTRUNCATD WORK_DIR
# With KEEP_SCREENSHOTS=1 the screenshots stay in WORK_DIR. Exit 77: skipped
# (GNOME Shell cannot run here).
set -uo pipefail

extension=$1 daemon=$2 work=$3
uuid=$(basename -- "$extension")
shell_pid="" daemon_pid=""
failures=0

cleanup() {
    [[ -z $shell_pid ]] || kill "$shell_pid" 2> /dev/null
    [[ -z $daemon_pid ]] || kill "$daemon_pid" 2> /dev/null
    wait
}
trap cleanup EXIT

shell_eval() { # prints the JSON result; fails when the script threw
    local reply
    reply=$(gdbus call --session -d org.gnome.Shell -o /org/gnome/Shell -m org.gnome.Shell.Eval "$1" 2>&1)
    if [[ $reply != "(true, "* ]]; then
        printf '%s\n' "$reply" >&2
        return 1
    fi
    reply=${reply#"(true, '"}
    printf '%s\n' "${reply%"')"}"
}
# until_true DESCRIPTION SCRIPT: the script gives true within 6 s.
until_true() {
    local i result=""
    for ((i = 0; i < 60; ++i)); do
        result=$(shell_eval "Boolean($2)" 2> /dev/null)
        [[ $result == true ]] && { echo "PASS: $1"; return 0; }
        sleep 0.1
    done
    echo "FAIL: $1 ($(shell_eval "$2" 2>&1))"
    failures=$((failures + 1))
}
screenshot() {
    [[ -n ${KEEP_SCREENSHOTS:-} ]] || return 0
    sleep 0.6
    gdbus call --session -d org.gnome.Shell -o /org/gnome/Shell/Screenshot \
        -m org.gnome.Shell.Screenshot.Screenshot false false "$work/$1.png" > /dev/null
}

mkdir -p "$XDG_CONFIG_HOME/glib-2.0/settings" "$XDG_DATA_HOME/gnome-shell/extensions" "$XDG_DATA_HOME/AQTRunCat/metrics/dice/d6"
rm -rf -- "${XDG_DATA_HOME:?}/gnome-shell/extensions/$uuid"
cp -r -- "$extension" "$XDG_DATA_HOME/gnome-shell/extensions/"
printf '[org/gnome/shell]\nenabled-extensions=["%s"]\nwelcome-dialog-last-shown-version="99"\n' "$uuid" |
    tr '"' "'" > "$XDG_CONFIG_HOME/glib-2.0/settings/keyfile"
echo '{"id":"dice","title":"Dice","source":{"type":"group"}}' > "$XDG_DATA_HOME/AQTRunCat/metrics/dice/metric.json"
echo '{"id":"d6","title":"D6","source":{"type":"command","executable":"/bin/echo","arguments":["4"],"intervalSeconds":60,"timeoutSeconds":5},"display":{"normalizedRange":{"minimum":0,"maximum":6}}}' \
    > "$XDG_DATA_HOME/AQTRunCat/metrics/dice/d6/metric.json"

"$daemon" > "$work/daemon.log" 2>&1 & daemon_pid=$!
gnome-shell --headless --unsafe-mode --no-x11 --virtual-monitor 1280x800 --wayland-display aqtruncat-test \
    > "$work/shell.log" 2>&1 & shell_pid=$!
for ((i = 0; i < 150; ++i)); do
    shell_eval 1 > /dev/null 2>&1 && break
    if ! kill -0 "$shell_pid" 2> /dev/null; then
        echo "SKIP: GNOME Shell cannot run headless here:"
        tail -n 5 "$work/shell.log"
        exit 77
    fi
    sleep 0.1
done

item="Main.panel.statusArea['$uuid']"
until_true "the extension is active and in the panel" "$item"
shell_eval "globalThis.aqt = $item; Main.overview.hide(); 1" > /dev/null
until_true "it is connected to the backend" "aqt._client.connected"
until_true "the runner's frames are loaded" "aqt._view._contents.length > 0"
until_true "the runner is animated" "aqt._view._timerId > 0"
until_true "with the popup closed the metrics are not followed" "!aqt._client.metricsCurrent"
shell_eval "aqt.menu.open(); 1" > /dev/null
until_true "the popup lists the built-in metrics" "aqt._popup._sections.builtin._rows.has('memory')"
until_true "a group shows its child's value" \
    "[...aqt._popup._sections.custom._rows.values()].some(row => row._cellLines.some(cell => cell._value.text === '4'))"
until_true "rows do not overlap" \
    "Object.values(aqt._popup._sections).every(({_list}) => _list.get_children().every((row, i, rows) => i === 0 || row.y >= rows[i - 1].y + rows[i - 1].height))"
screenshot popup
kill "$daemon_pid"; wait "$daemon_pid"; daemon_pid=""
until_true "without the backend the runner stands still" "aqt._client.status === 'unavailable' && aqt._view._timerId === 0"
until_true "and the popup says so" "aqt._popup._placeholder.visible && aqt._popup._retry.visible"
screenshot unavailable
"$daemon" >> "$work/daemon.log" 2>&1 & daemon_pid=$!
until_true "a new backend is picked up" "aqt._client.connected && aqt._view._timerId > 0 && aqt._popup._scroll.visible"
for ((i = 0; i < 3; ++i)); do
    shell_eval "Main.extensionManager.disableExtension('$uuid'); 1" > /dev/null
    until_true "disabled: nothing is left in the panel" "!$item"
    shell_eval "Main.extensionManager.enableExtension('$uuid'); 1" > /dev/null
    until_true "enabled again" "$item"
done
until_true "one tooltip after three cycles" \
    "Main.uiGroup.get_children().filter(actor => actor.style_class === 'aqtruncat-tooltip').length === 1"

kill "$shell_pid"; wait "$shell_pid"; shell_pid=""
if grep -n -B8 -F "$uuid/" "$work/shell.log"; then
    echo "FAIL: GNOME Shell logged messages from the extension (above)"
    failures=$((failures + 1))
fi
echo "$failures failures"
((failures == 0))
