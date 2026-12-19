#!/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p downloads
export COPYFILE_DISABLE=1
(cd mac; bash build.sh; zip -q -X -r ../downloads/ScreenLink-3.1.0-Mac-arm64.zip ScreenLinkAuto.app Install.command ShowPairing.command -x '*.DS_Store')
(cd windows; bash buildwin.sh; zip -X -q ../downloads/ScreenLink-3.1.0-Windows.zip ScreenLinkAuto.exe Install.cmd Update.cmd Uninstall.cmd)
(cd extras; zip -X -q ../downloads/Input-Helpers.zip *.command *.c)
(cd downloads; openssl dgst -sha256 *.zip > SHA256.txt)
