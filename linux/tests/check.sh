#!/bin/sh
# Never borrow the logged-in session's AT-SPI bus, X display or desktop profile.
set -eu
cd "$(dirname "$0")/.."
sandbox=$(mktemp -d)
trap 'rm -rf "$sandbox"' EXIT
export XDG_RUNTIME_DIR="$sandbox" XDG_CACHE_HOME="$sandbox/cache"
export XDG_CONFIG_HOME="$sandbox/config" XDG_DATA_HOME="$sandbox/data"
export XDG_SESSION_TYPE=x11 XDG_CURRENT_DESKTOP=Test GIO_USE_VFS=local
unset AT_SPI_BUS_ADDRESS DBUS_SESSION_BUS_ADDRESS SESSION_MANAGER
xvfb-run -a -s '-screen 0 1600x1050x24' /usr/bin/dbus-run-session -- \
    /usr/bin/python3 -EsB tests/integration.py "$sandbox" "$@"
