#!/bin/sh
# VM app: records "<reservation-id>/<vm-id>" in $CLOUDIST_TEST_LOG and runs
# for about 0.3 s.
cd -P . || exit 1
vm=${PWD##*/}
parent=${PWD%/*}
echo "${parent##*/}/$vm" >> "$CLOUDIST_TEST_LOG"
exec sleep 0.3
