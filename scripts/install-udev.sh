#!/bin/sh
# Install the udev rule for the dongle. Needs root.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
RULE=61-openrgb-hi75c-pro-dongle.rules

install -m 0644 "$ROOT/udev/$RULE" "/etc/udev/rules.d/$RULE"
udevadm control --reload
udevadm trigger --action=change --subsystem-match=hidraw
udevadm settle
echo "installed /etc/udev/rules.d/$RULE"
