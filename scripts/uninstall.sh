#!/bin/sh
# Remove the plugin. The "Serve All Controllers" setting and the udev rule stay, see README.
set -e
CONFIG="${XDG_CONFIG_HOME:-$HOME/.config}/OpenRGB"

rm -f "$CONFIG/plugins/hi75c-pro-dongle.so"
echo "removed the plugin, restart OpenRGB to finish"
echo "udev rule: sudo rm /etc/udev/rules.d/61-openrgb-hi75c-pro-dongle.rules"
