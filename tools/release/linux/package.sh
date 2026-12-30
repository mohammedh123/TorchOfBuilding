#!/usr/bin/env bash
# Puts the Linux app and the Qt it needs in one folder that runs where it is unpacked (.github/workflows/linux-app.yml).
#   package.sh <folder to make> <Qt folder, .../6.8.0/gcc_64> <program> [<program> ...]
# The programs go in the folder, Qt's libraries in lib/, its plugins in plugins/. What every desktop has and must match its
# drivers or settings stays the system's: glibc, libstdc++, OpenGL, X11 itself, fontconfig, freetype, glib, dbus, Kerberos.
# The data folder, the read-me and the licence are added by the workflow.
set -euo pipefail
out=$1; qt=$2; shift 2
mkdir -p "$out/lib" "$out/plugins"
cp "$@" "$out/"
for plugin in platforms/libqxcb.so platforms/libqoffscreen.so imageformats/libqjpeg.so imageformats/libqgif.so imageformats/libqico.so \
              tls/libqopensslbackend.so platforminputcontexts/libcomposeplatforminputcontextplugin.so \
              platforminputcontexts/libibusplatforminputcontextplugin.so platformthemes/libqxdgdesktopportal.so; do
    mkdir -p "$out/plugins/$(dirname "$plugin")"
    cp "$qt/plugins/$plugin" "$out/plugins/$plugin"
done
printf '[Paths]\nPrefix = .\nPlugins = plugins\n' > "$out/qt.conf"

# Qt and ICU, X11's helper libraries (libxcb-cursor above all: many distributions leave it out) and OpenSSL, which Qt
# opens by name. Asked again until nothing new comes: a library brings its own.
bundled='^(libQt6|libicu|libxcb-|libxkbcommon|libssl|libcrypto|libpcre2-16|libb2|libdouble)'
declare -A seen
queue=("$out"/plugins/*/*.so)
for program in "$@"; do queue+=("$out/$(basename "$program")"); done
for ssl in libssl.so.3 libcrypto.so.3; do cp -L "$(ldconfig -p | awk -v n="$ssl" '$1 == n && /x86-64/ {print $NF; exit}')" "$out/lib/$ssl"; done
while ((${#queue[@]})); do
    file=${queue[0]}; queue=("${queue[@]:1}")
    while read -r name path; do
        [[ $name =~ $bundled && -z ${seen[$name]:-} ]] || continue
        [[ -f $path ]] || { echo "not found: $name, needed by $file"; exit 1; }
        seen[$name]=1
        [[ -f $out/lib/$name ]] || cp -L "$path" "$out/lib/$name"
        queue+=("$out/lib/$name")
    done < <(LD_LIBRARY_PATH="$qt/lib" ldd "$file" | awk '$2 == "=>" {print $1, ($3 == "not" ? "missing" : $3)}')
done
for lib in "$out"/lib/*; do patchelf --set-rpath '$ORIGIN' "$lib"; done
for plugin in "$out"/plugins/*/*.so; do patchelf --set-rpath '$ORIGIN/../../lib' "$plugin"; done
for program in "$@"; do patchelf --set-rpath '$ORIGIN/lib' "$out/$(basename "$program")"; done
ls "$out/lib"
du -sh "$out"
