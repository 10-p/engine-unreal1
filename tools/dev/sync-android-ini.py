#!/usr/bin/env python3
"""Regenerate Engine/Config/android/{Default,DefUser}.ini from the native files.

  tools/dev/sync-android-ini.py            rewrite the Android files
  tools/dev/sync-android-ini.py --check    exit 1 if they are not what this script would write

The Android app carries Engine/Config/android's inis in its APK and installs them into the game folder's System/
before the game starts (Android/app/build.gradle, GameFolder.installSystemFiles), as the native run copies
Engine/Config's inis into a run tree. They are the native files with the differences listed in DELTAS below and
nothing else, so a change of the native defaults reaches the device without anybody copying it. Bytes are kept as
they are (Latin-1) and the files are LF: a CR in a native file stops the script.
"""
import os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
cfg = os.path.join(here, '..', '..', 'Engine', 'Config')
out_dir = os.path.join(cfg, 'android')

# (file, section, key, native value expected or None when the native file must not have it, Android value or None to
# leave the key out)
DELTAS = [
    # The window is the whole screen: the client does not read this key on Android.
    ('Default.ini', 'NSDLDrv.NSDLClient', 'BorderlessFullscreen', 'True', None),
] + [
    # XOpenGL on GLES 3.0: the web's profile and feature set.
    ('Default.ini', 'XOpenGLDrv.XOpenGLRenderDevice', key, None, value) for key, value in (
        ('OpenGLVersion', 'ES_WEBGL'), ('UseVSync', 'On'), ('UseBufferInvalidation', 'False'))
]

def build(name):
    data = open(os.path.join(cfg, name), 'rb').read().decode('latin-1')
    if '\r' in data:
        sys.exit('%s has CR line endings: Engine/Config is LF' % name)
    lines = data.split('\n')
    for f, section, key, native, android in DELTAS:
        if f != name:
            continue
        cur = None; done = False
        if native is None:
            head = lines.index('[' + section + ']')
            end = head + 1
            while end < len(lines) and '=' in lines[end]:
                if lines[end].startswith(key + '='):
                    sys.exit('%s [%s] %s: the native file has it, this script expects it not to: update DELTAS' % (name, section, key))
                end += 1
            lines.insert(end, key + '=' + android)
            continue
        for i, line in enumerate(lines):
            m = re.match(r'\[(.+)\]\s*$', line)
            if m:
                cur = m.group(1); continue
            if cur == section and line.startswith(key + '='):
                if line != key + '=' + native:
                    sys.exit('%s [%s] %s: the native file has %r, this script expects %r: update DELTAS' % (name, section, key, line, key + '=' + native))
                if android is None:
                    del lines[i]
                else:
                    lines[i] = key + '=' + android
                done = True
                break
        if not done:
            sys.exit('%s: [%s] %s not found' % (name, section, key))
    return '\n'.join(lines).encode('latin-1')

def main():
    check = '--check' in sys.argv
    bad = 0
    if not check:
        os.makedirs(out_dir, exist_ok=True)
    for name in ('Default.ini', 'DefUser.ini'):
        want = build(name)
        path = os.path.join(out_dir, name)
        have = open(path, 'rb').read() if os.path.exists(path) else b''
        if have == want:
            print('android/%s is up to date' % name)
        elif check:
            print('android/%s is not the native file with the Android deltas (run tools/dev/sync-android-ini.py)' % name); bad = 1
        else:
            tmp = path + '.tmp'
            open(tmp, 'wb').write(want); os.replace(tmp, path)
            print('android/%s rewritten (%d bytes)' % (name, len(want)))
    sys.exit(bad)

main()
