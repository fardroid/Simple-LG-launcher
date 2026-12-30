# The Home key helper (tools/homehook/homekey.py): which keys are Home, and what is closed for one.   Run: make test
import importlib.util
import os
import struct
import sys
import tempfile
import time

sys.dont_write_bytecode = True
SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools', 'homehook', 'homekey.py')
fail = 0


def check(what, got, want):
    global fail
    print('ok   ' + what if got == want else 'FAIL %s (got %r, wanted %r)' % (what, got, want))
    fail = fail or got != want


def load(full_home):
    """The helper on a TV with or without the full-screen LG Home of webOS 4.x."""
    t = tempfile.mkdtemp()
    for d in ['apps/com.webos.app.fullhome'] * full_home + ['launcher']:
        os.makedirs(t + '/' + d)
        open(t + '/' + d + '/appinfo.json', 'w').close()
    os.environ.update(SYSAPPS=t + '/apps', LAUNCHER=t + '/launcher', TAKEOVER=t + '/none', ALLOW=t + '/allow', LOG=t + '/log')
    spec = importlib.util.spec_from_file_location('homekey', SCRIPT)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    m.calls = []
    m.luna = lambda method, payload: m.calls.append(method + ' ' + payload)
    m.CLOSE_AT = (0.0,)
    return m


def key(m, code, value=1, kind=1):
    return struct.pack(m.EVENT, 0, 0, kind, code, value)


m = load(False)
check('homekey: every Home key', [c for c in (1198, 102, 773, 774, 125) if not m.home_down(key(m, c))], [])
check('homekey: no other key (OK, Back, volume, 3D, a colour)', [c for c in (28, 412, 115, 821, 398) if m.home_down(key(m, c))], [])
check('homekey: not its release, its repeats or another kind of event', [m.home_down(key(m, 773, 0)), m.home_down(key(m, 773, 2)), m.home_down(key(m, 773, 1, 4))], [False] * 3)
check('homekey: among other events, and a cut-off one', m.home_down(key(m, 28) + key(m, 773) + b'\0' * 5), True)
m.pressed('test')
time.sleep(0.2)
check('homekey: the launcher opened, LG Home closed', m.calls, ['launch {"id":"tld.my.simplelauncher"}', 'closeByAppId {"id":"com.webos.app.home"}'])
m = load(True)
m.pressed('test')
time.sleep(0.2)
check('homekey: webOS 4.x: its full-screen LG Home too', m.calls[1:], ['closeByAppId {"id":"com.webos.app.home"}', 'closeByAppId {"id":"com.webos.app.fullhome"}'])
check('homekey: webOS 4.x: seen as it starts', m.home_starting('{"appId":"com.webos.app.fullhome","event":"splash"}'), True)
sys.exit(1 if fail else 0)
