# Brother Laser GDI (`brlaser`) Protocol Reference

The portable C encoder in `components/brlaser/` implements the Brother monochrome
laser raster wire protocol (PJL job framing + `1030m` delta/RLE band compression)
originally reverse-engineered and published in **brlaser**:

- Upstream project: <https://github.com/pdewacht/brlaser>
- Maintained fork: <https://github.com/Owl-Maintain/brlaser>
- Original copyright: Copyright 2013 Peter De Wachter
- Upstream license: GNU General Public License, version 2 or later (`GPL-2.0-or-later`)

This ESP32-S3 port is distributed under the repository's `GPL-3.0-or-later` license,
which is compatible with `GPL-2.0-or-later`.

> **Hardware validation notice:** This C port has been compile-verified and
> protocol-unit-tested against the upstream `brlaser` encoding rules, but has not
> yet been tested on a physical Brother printer attached to an ESP32-S3 board.
