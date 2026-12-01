#!/bin/sh
set -eu
umask 022

NAME=csv2json
VERSION=$(cat VERSION)

# Версия в файле VERSION должна совпадать с тегом
if [ "${GITHUB_REF_TYPE:-}" = "tag" ]; then
    TAGS=$GITHUB_REF_NAME
else
    TAGS=$(git tag --points-at HEAD)
fi
if [ -n "$TAGS" ] && ! printf '%s\n' "$TAGS" | grep -qxF "v$VERSION"; then
    echo "Ошибка: версия $VERSION из файла VERSION не совпадает с тегом: $TAGS" >&2
    exit 1
fi
ARCH=$(dpkg --print-architecture)
ROOT=build/pkg/${NAME}_${VERSION}_${ARCH}

# Флаги усиления защиты, принятые в Debian и Ubuntu
CFLAGS="$(dpkg-buildflags --get CFLAGS)"
LDFLAGS="$(dpkg-buildflags --get LDFLAGS)"
CPPFLAGS="$(dpkg-buildflags --get CPPFLAGS)"
export CFLAGS LDFLAGS CPPFLAGS

cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=OFF
cmake --build build/release
rm -rf "$ROOT"
DESTDIR="$PWD/$ROOT" cmake --install build/release --strip

# Зависимости определяются по библиотекам, с которыми связан файл
mkdir -p debian && touch debian/control
DEPENDS=$(dpkg-shlibdeps -O -e"$ROOT/usr/bin/$NAME" | sed 's/^shlibs:Depends=//')
rm -rf debian

mkdir -p "$ROOT/DEBIAN" "$ROOT/usr/share/doc/$NAME" dist
sed -e "s/@VERSION@/$VERSION/" -e "s/@ARCH@/$ARCH/" -e "s/@DEPENDS@/$DEPENDS/" \
    packaging/DEBIAN/control > "$ROOT/DEBIAN/control"
install -m 0644 packaging/DEBIAN/conffiles "$ROOT/DEBIAN/conffiles"
install -m 0644 packaging/copyright "$ROOT/usr/share/doc/$NAME/copyright"
gzip -9n -c packaging/changelog > "$ROOT/usr/share/doc/$NAME/changelog.gz"

dpkg-deb --root-owner-group --build "$ROOT" dist/
