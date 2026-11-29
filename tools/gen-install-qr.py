#!/usr/bin/env python3
"""The site's FBI Remote Install QR code: docs/images/install-cia.svg.

FBI (Remote Install > Scan QR Code) downloads and installs the URL the code
holds. It points at the latest release's CIA, so it never needs
regenerating for a new version; only if the repo or file name changes.

Needs segno (pip install segno). Run from the repo root:
    python3 tools/gen-install-qr.py
"""
import segno

URL = "https://github.com/noble1911/vibe-machine/releases/latest/download/vibe-machine.cia"

qr = segno.make(URL, error="m")
qr.save("docs/images/install-cia.svg", scale=1, border=4, dark="#1b1029",
        light="#ffffff", svgclass=None, lineclass=None, omitsize=True,
        title="Install Vibe Machine with FBI")
print(f"docs/images/install-cia.svg: version {qr.version}, {URL}")
