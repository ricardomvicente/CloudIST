#!/bin/sh
# VM app: records "<reservation-id>/<vm-id>" (taken from its current directory,
# /tmp/CloudIST-<n>/<reservation-id>/<vm-id>) in $CLOUDIST_TEST_LOG and exits.
# Only shell builtins are used, so it needs very little CPU (cpulimit).
cd -P . || exit 1
vm=${PWD##*/}
parent=${PWD%/*}
echo "${parent##*/}/$vm" >> "$CLOUDIST_TEST_LOG"
