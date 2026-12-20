#!/bin/bash
# Usage: check-install.sh BUILD_DIR DESTDIR CATEGORIES_DIR
# Installs the build into DESTDIR and checks that the category files are directly in CATEGORIES_DIR
set -e
BUILD_DIR=$1
DEST=$2
CATEGORIES_DIR=$3
rm -rf "$DEST"
DESTDIR=$DEST cmake --install "$BUILD_DIR" > /dev/null
for name in x-nemo.battery.conf x-nemo.calendar.reminder.conf; do
    if [ ! -f "$DEST$CATEGORIES_DIR/$name" ]; then
        echo "$DEST$CATEGORIES_DIR/$name is missing"
        exit 1
    fi
done
