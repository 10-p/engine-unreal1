#!/usr/bin/env python3
"""Engine/Config/{Default,DefUser}.ini from Engine/Config/web/: the web inis with the native differences below.

    tools/dev/sync-native-ini.py          # rewrite the native pair
    tools/dev/sync-native-ini.py --check  # exit 1 when a rewrite would change them

A web line a difference expects and does not find stops the script, so a change on the web side is seen.
"""
import re
import sys
from pathlib import Path

CONFIG = Path(__file__).resolve().parents[2] / "Engine" / "Config"

# XOpenGL's GL profile, VSync and buffers: natively the driver's compiled defaults.
XOPENGL_WEB_KEYS = (
    "OpenGLVersion=ES_WEBGL",
    "UseVSync=Adaptive",
    "UseBufferInvalidation=False",
)


def replace(text, old, new):
    if text.count(old) != 1:
        sys.exit(f"sync-native-ini: expected once in the web ini, found {text.count(old)} times: {old!r}")
    return text.replace(old, new)


def native_default(text):
    # The web's own driver sections go; the client rate and tick rates apply to the TCP driver.
    text, dropped = re.subn(r"\[WebRTCDrv\.WebRTCNetDriver\]\n(?:[^\[\n][^\n]*\n)+\n?", "", text)
    if dropped != 1:
        sys.exit("sync-native-ini: no [WebRTCDrv.WebRTCNetDriver] section in the web ini")
    text, dropped = re.subn(r"(?:;[^\n]*\n)*\[ProxyNetDrv\.ProxyNetDriver\]\n(?:[^\[\n][^\n]*\n)+\n?", "", text)
    if dropped != 1:
        sys.exit("sync-native-ini: no [ProxyNetDrv.ProxyNetDriver] section in the web ini")
    text = replace(text, " In Proxy networking the web build answers them from the game proxy's list.", "")
    head, tcp = text.split("[IpDrv.TcpNetDriver]\n", 1)
    tcp, rest = tcp.split("\n[", 1)
    tcp = replace(tcp, "MaxClientRate=20000", "MaxClientRate=1000000")
    text = head + "[IpDrv.TcpNetDriver]\n" + tcp + "\n[" + rest
    text = replace(text, "; Web: OpenGLVersion is ES_WEBGL whatever this says.\n", "")
    for line in XOPENGL_WEB_KEYS:
        text = replace(text, line + "\n", "")
    # The desktop window: fullscreen at the display's own resolution.
    return replace(text, "StartupFullscreen=False\n", "StartupFullscreen=False\nBorderlessFullscreen=True\n")


def main():
    check = sys.argv[1:] == ["--check"]
    stale = 0
    for name, convert in (("Default.ini", native_default), ("DefUser.ini", lambda text: text)):
        want = convert((CONFIG / "web" / name).read_text(encoding="latin-1"))
        path = CONFIG / name
        if path.exists() and path.read_text(encoding="latin-1") == want:
            continue
        stale = 1
        if check:
            print(f"{path} is out of date: run tools/dev/sync-native-ini.py")
        else:
            path.write_text(want, encoding="latin-1")
            print(f"wrote {path}")
    return stale if check else 0


if __name__ == "__main__":
    sys.exit(main())
