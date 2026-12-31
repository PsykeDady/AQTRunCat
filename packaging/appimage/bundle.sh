#!/usr/bin/env bash
# Turn an installed tree (DESTDIR, prefix /usr) into an AppImage with Qt.
# Run by packaging/build-package.sh in a Debian container, not on a desktop.
# Usage: bundle.sh APPDIR OUTPUT_FILE

set -Eeuo pipefail

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
app=$1
output=$2
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

# Pinned: the runtime is the first code that runs on the user's machine.
runtime_url=https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
runtime_sha256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

libs=$app/usr/lib/bundle
plugins=$app/usr/plugins
qt=$(qtpaths6 --query QT_INSTALL_PLUGINS)
mkdir -p "$libs" "$plugins"

# Qt loads these at run time, so ldd does not list them.
shopt -s nullglob
for source in "$qt"/platforms/libqwayland*.so "$qt"/platforms/libqxcb.so \
    "$qt"/wayland-shell-integration "$qt"/wayland-decoration-client \
    "$qt"/wayland-graphics-integration-client "$qt"/xcbglintegrations \
    "$qt"/imageformats/libqsvg.so "$qt"/iconengines \
    "$qt"/platformthemes/libqxdgdesktopportal.so; do
    [[ -e $source ]] || continue
    target=$plugins/${source#"$qt"/}
    mkdir -p "$(dirname -- "$target")"
    cp -rL -- "$source" "$target"
done
[[ -e $plugins/platforms/libqxcb.so ]] || { echo "bundle.sh: no xcb platform plugin" >&2; exit 1; }
compgen -G "$plugins/platforms/libqwayland*.so" >/dev/null ||
    { echo "bundle.sh: no Wayland platform plugin" >&2; exit 1; }

mapfile -t programs < <(find "$app/usr/bin" -type f)
mapfile -t modules < <(find "$plugins" -name '*.so')

# Everything but the C library, which must be the host's.
ldd "${programs[@]}" "${modules[@]}" >"$work/ldd"
if grep 'not found' "$work/ldd"; then
    echo "bundle.sh: missing libraries" >&2
    exit 1
fi
awk '$3 ~ /^\//{print $3}' "$work/ldd" | sort -u |
    grep -vE '/(libc|libm|libdl|libpthread|librt|libresolv|ld-linux[^/]*)\.so' |
    while IFS= read -r library; do
        cp -L -- "$library" "$libs/"
        # The licence of each bundled library travels with it.
        package=$(dpkg -S "$(realpath -- "$library")" 2>/dev/null | head -n1 | cut -d: -f1) || true
        if [[ -n $package && -e /usr/share/doc/$package/copyright ]]; then
            mkdir -p "$app/usr/share/doc/$package"
            cp -L -- "/usr/share/doc/$package/copyright" "$app/usr/share/doc/$package/"
        fi
    done

patchelf --force-rpath --set-rpath '$ORIGIN/../lib/bundle' "${programs[@]}"
patchelf --force-rpath --set-rpath '$ORIGIN' "$libs"/*
patchelf --force-rpath --set-rpath '$ORIGIN/../../lib/bundle' "${modules[@]}"
printf '[Paths]\nPrefix = ..\nPlugins = plugins\n' >"$app/usr/bin/qt.conf"

gcc -O2 -static -o "$app/AppRun" "$here/apprun.c"
cp "$app/usr/share/applications/aqtruncat.desktop" "$app/"
cp "$app/usr/share/icons/hicolor/scalable/apps/aqtruncat.svg" "$app/"
ln -sf aqtruncat.svg "$app/.DirIcon"

curl -fsSL --retry 3 -o "$work/runtime" "$runtime_url"
echo "$runtime_sha256  $work/runtime" | sha256sum --check --quiet
mksquashfs "$app" "$work/root.sqfs" -noappend -comp zstd -root-owned -quiet -no-progress
cat "$work/runtime" "$work/root.sqfs" >"$output"
chmod 755 "$output"
