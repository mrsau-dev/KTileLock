These three unmodified GPL-2.0-or-later headers come from
[KWin 6.6.7](https://github.com/KDE/kwin/tree/v6.6.7/src). Kubuntu exposes
the corresponding C++ symbols in libkwin but omits the tile declarations
from kwin-dev. Prefer distro headers when present. Review these signatures
against the matching release before porting to a new KWin series.
