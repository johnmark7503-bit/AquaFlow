#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT_DIR"

MINGW_PREFIX="${MINGW_PREFIX:-/mingw64}"
CC="${CC:-$MINGW_PREFIX/bin/gcc}"
PKG_CONFIG="${PKG_CONFIG:-$MINGW_PREFIX/bin/pkg-config}"
WINDRES="${WINDRES:-$MINGW_PREFIX/bin/windres}"
LDD="${LDD:-/usr/bin/ldd}"
PKG="gtk4 sqlite3 json-glib-1.0 libcurl"
WORK_DIR="$ROOT_DIR/build/dist-work"
DIST_DIR="$ROOT_DIR/dist/AquaFlow"

for tool in "$CC" "$PKG_CONFIG" "$WINDRES" "$LDD"; do
    if [[ ! -x "$tool" ]]; then
        printf 'Required tool is missing: %s\n' "$tool" >&2
        exit 1
    fi
done
if [[ ! -d "$MINGW_PREFIX/share/glib-2.0/schemas" ||
      ! -d "$MINGW_PREFIX/lib/gdk-pixbuf-2.0/2.10.0" ]]; then
    printf 'MINGW_PREFIX is not a complete GTK runtime: %s\n' "$MINGW_PREFIX" >&2
    exit 1
fi

export PATH="$DIST_DIR/bin:$MINGW_PREFIX/bin:$PATH"
mkdir -p "$WORK_DIR" "$DIST_DIR/bin"
rm -f "$WORK_DIR"/*.o "$WORK_DIR/aquaflow.exe"
rm -f "$DIST_DIR/bin/aquaflow.exe" "$DIST_DIR/bin"/*.dll
rm -f "$DIST_DIR/config/google_oauth.json"
rm -rf "$DIST_DIR/share/glib-2.0/schemas" "$DIST_DIR/share/gtk-4.0" \
       "$DIST_DIR/share/icons/Adwaita" "$DIST_DIR/share/icons/hicolor" \
       "$DIST_DIR/lib"

read -r -a pkg_cflags <<< "$("$PKG_CONFIG" --cflags $PKG)"
read -r -a pkg_libs <<< "$("$PKG_CONFIG" --libs $PKG)"
sources=(
    src/main.c
    src/app.c
    src/db.c
    src/core.c
    src/brand_header.c
    src/profile_menu.c
)
resource_object=()
if [[ -f resources/aquaflow.ico ]]; then
    "$WINDRES" resources.rc -O coff -o "$WORK_DIR/resources.o"
    resource_object=("$WORK_DIR/resources.o")
else
    printf 'Note: resources/aquaflow.ico was not supplied; building without the custom app icon.\n' >&2
fi

"$CC" -std=c11 -Wall -Wextra -Wpedantic -O2 -DNDEBUG -s \
    "${pkg_cflags[@]}" "${sources[@]}" "${resource_object[@]}" \
    "${pkg_libs[@]}" -mwindows -o "$WORK_DIR/aquaflow.exe"
cp "$WORK_DIR/aquaflow.exe" "$DIST_DIR/bin/aquaflow.exe"
cp -a "$ROOT_DIR/assets" "$DIST_DIR/"

mkdir -p "$DIST_DIR/share/glib-2.0" "$DIST_DIR/share/icons"
cp -a "$MINGW_PREFIX/share/glib-2.0/schemas" \
    "$DIST_DIR/share/glib-2.0/"
for theme in Adwaita hicolor; do
    if [[ ! -d "$MINGW_PREFIX/share/icons/$theme" ]]; then
        printf 'Required icon theme is missing: %s/share/icons/%s\n' \
            "$MINGW_PREFIX" "$theme" >&2
        exit 1
    fi
    cp -a "$MINGW_PREFIX/share/icons/$theme" "$DIST_DIR/share/icons/"
done
if [[ -d "$MINGW_PREFIX/share/gtk-4.0" ]]; then
    cp -a "$MINGW_PREFIX/share/gtk-4.0" "$DIST_DIR/share/"
fi
if [[ -d "$MINGW_PREFIX/share/themes/Adwaita" ]]; then
    mkdir -p "$DIST_DIR/share/themes"
    cp -a "$MINGW_PREFIX/share/themes/Adwaita" "$DIST_DIR/share/themes/"
fi
if [[ -d "$MINGW_PREFIX/share/fonts" ]]; then
    cp -a "$MINGW_PREFIX/share/fonts" "$DIST_DIR/share/"
fi
if [[ -d "$MINGW_PREFIX/etc/fonts" ]]; then
    mkdir -p "$DIST_DIR/etc"
    cp -a "$MINGW_PREFIX/etc/fonts" "$DIST_DIR/etc/"
fi
mkdir -p "$DIST_DIR/lib"
cp -a "$MINGW_PREFIX/lib/gdk-pixbuf-2.0" "$DIST_DIR/lib/"
if [[ -d "$MINGW_PREFIX/lib/gio" ]]; then
    cp -a "$MINGW_PREFIX/lib/gio" "$DIST_DIR/lib/"
fi
if [[ -f "$ROOT_DIR/config/google_oauth.json" ]]; then
    mkdir -p "$DIST_DIR/config"
    cp -f "$ROOT_DIR/config/google_oauth.json" \
        "$DIST_DIR/config/google_oauth.json"
fi

copy_dependencies() {
    local binary="$1"
    local output
    if ! output="$("$LDD" "$binary" 2>&1)"; then
        printf 'ldd failed for %s:\n%s\n' "$binary" "$output" >&2
        return 1
    fi
    if grep -qi 'not found' <<< "$output"; then
        printf 'Unresolved dependency for %s:\n%s\n' "$binary" "$output" >&2
        return 1
    fi
    while IFS= read -r dependency; do
        [[ -n "$dependency" ]] || continue
        if [[ "$dependency" =~ ^[A-Za-z]:[\\/].* ]]; then
            dependency="$(cygpath -u "$dependency")"
        fi
        local normalized="${dependency,,}"
        local windows_root
        windows_root="$(cygpath -u "${WINDIR:-C:\\Windows}" | tr '[:upper:]' '[:lower:]')"
        if [[ "$normalized" == "$windows_root/"* ]]; then
            continue
        fi
        if [[ "$normalized" == /usr/bin/* ]]; then
            printf 'Unexpected MSYS runtime dependency: %s (use MinGW-w64 libraries)\n' \
                "$dependency" >&2
            return 1
        fi
        if [[ ! -f "$dependency" ]]; then
            printf 'ldd reported a missing dependency path: %s\n' "$dependency" >&2
            return 1
        fi
        local destination="$DIST_DIR/bin/$(basename "$dependency")"
        if [[ "$(cygpath -u "$dependency")" != "$(cygpath -u "$destination")" ]]; then
            cp -f "$dependency" "$destination"
        fi
    done < <(awk '$2 == "=>" && $3 != "not" { print $3 }' <<< "$output")
}

copy_dependencies "$DIST_DIR/bin/aquaflow.exe"
for module_dir in \
    "$DIST_DIR/lib/gdk-pixbuf-2.0/2.10.0/loaders" \
    "$DIST_DIR/lib/gio/modules"; do
    [[ -d "$module_dir" ]] || continue
    while IFS= read -r -d '' module; do
        copy_dependencies "$module"
    done < <(find "$module_dir" -type f -iname '*.dll' -print0)
done

validate_runtime() {
    local binary="$1"
    local output
    if ! output="$(PATH="$DIST_DIR/bin:/usr/bin" "$LDD" "$binary" 2>&1)"; then
        printf 'Could not validate bundled dependencies for %s:\n%s\n' \
            "$binary" "$output" >&2
        return 1
    fi
    if grep -qi 'not found' <<< "$output"; then
        printf 'Bundle still has missing dependencies for %s:\n%s\n' \
            "$binary" "$output" >&2
        return 1
    fi
    if grep -Eiq '=> /(mingw64|ucrt64|clang64)/bin/' <<< "$output"; then
        printf 'Bundle still resolves a DLL from an MSYS2 toolchain for %s:\n%s\n' \
            "$binary" "$output" >&2
        return 1
    fi
}

validate_runtime "$DIST_DIR/bin/aquaflow.exe"
for module_dir in \
    "$DIST_DIR/lib/gdk-pixbuf-2.0/2.10.0/loaders" \
    "$DIST_DIR/lib/gio/modules"; do
    [[ -d "$module_dir" ]] || continue
    while IFS= read -r -d '' module; do
        validate_runtime "$module"
    done < <(find "$module_dir" -type f -iname '*.dll' -print0)
done

printf 'Standalone release created at %s\n' "$DIST_DIR"
rm -f "$WORK_DIR"/*.o "$WORK_DIR/aquaflow.exe"
rmdir "$WORK_DIR" 2>/dev/null || true
rmdir "$ROOT_DIR/build" 2>/dev/null || true
