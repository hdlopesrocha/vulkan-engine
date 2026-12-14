# FreeType headers (vendored)

Public FreeType 2.13.2 headers, copied from Ubuntu's `libfreetype-dev` package
so the font-to-SDF text path builds on hosts that only have the runtime
`libfreetype.so.6` installed. The Makefile prefers `pkg-config freetype2` when
the system development package is present; otherwise it adds
`third_party/freetype/include/freetype2` and links `-l:libfreetype.so.6`.

FreeType is distributed under the FreeType License (FTL) / GNU GPL v2; see
[`LICENSE`](LICENSE). Only the headers are vendored; the runtime library comes
from the host. Do not edit these files.
