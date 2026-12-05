# libinput quirks (1.20.0)

The bundled aarch64 `libinput.so.10` is **1.20.0** and hard-codes its data
directory to `/usr/share/libinput` (plus `/etc/libinput/local-overrides.quirks`).
Without these files libinput logs `failed to find data files` and falls back to
degraded device defaults.

Source: <https://gitlab.freedesktop.org/libinput/libinput/-/tree/1.20.0/quirks>

License: MIT (same as libinput). The files are copied verbatim from the
1.20.0 release tarball; do not edit them here.
