#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Gamepads being plugged, busy, stalled and pulled out, without a PC to play on."""
import json, os, random, subprocess, sys, tempfile, time, urllib.request

OUT = os.environ['OUT']
W = tempfile.mkdtemp()
for d in ('data', 'run'):
    os.mkdir(f'{W}/{d}')
os.mkfifo(W + '/usb')
log = open(W + '/log', 'wb')
svc = subprocess.Popen([OUT + '/moonlight', W + '/data', W + '/run'], stdout=log, stderr=log,
                       env=dict(os.environ, LD_LIBRARY_PATH=OUT, FAKE_USB=W + '/usb', ML_PORT='47812'))
bad = []
pipe = os.open(W + '/usb', os.O_RDWR)


def state():
    return json.loads(urllib.request.urlopen('http://127.0.0.1:47812/state?front=1', timeout=5).read())


def died(kind, value, trace):
    print(f'FAIL the service died: {value}\n' + open(W + '/log', errors='replace').read()[-5000:])


sys.excepthook = died


def usb(line):
    w = line.split()
    if w[0] == 'send':
        line = ' '.join(w + ['00'] * (22 - len(w)))
    os.write(pipe, (line + '\n').encode())


def ok(what, test, seconds=4):
    end = time.time() + seconds
    while time.time() < end:
        s = state()
        if test(s['pads']):
            print('ok   ' + what)
            return
        time.sleep(0.05)
    print('FAIL ' + what, s['pads'])
    bad.append(what)


X360, DS4 = '045e 028e ff 5d 1', '054c 09cc 3 0 0'
time.sleep(0.5)
usb('plug 1 ' + X360)
usb('plug 2 05ac 12a8 3 0 0')           # the iPhone must be left alone
usb('plug 3 0781 5581 8 6 50')
ok('only the gamepad is taken', lambda p: len(p) == 1)
usb('busy')
usb('plug 4 ' + DS4)
ok('a busy gamepad is tried again', lambda p: len(p) == 2)
usb('send 1 00 14 00 10')
ok('its button', lambda p: p[0]['b'] == 0x1000)
usb('stall 1')
usb('send 1 00 14 00 20')
time.sleep(0.5)
usb('send 1 00 14 00 20')
ok('a stalled line recovers', lambda p: any(x['b'] == 0x2000 for x in p))
usb('unplug 1')
ok('unplugged', lambda p: len(p) == 1)
usb('plug 1 ' + X360)
ok('back in the first place', lambda p: sorted(x['n'] for x in p) == [0, 1] or sorted(x['n'] for x in p) == [1, 2])
random.seed(3)
for i in range(400):                    # a loose connector
    n = random.choice((5, 6, 7))
    usb(random.choice((f'plug {n} {X360}', f'unplug {n}', f'unplug {n}', f'send {n} 00 14 00 10', f'stall {n}')))
    if i % 20 == 0:
        time.sleep(0.05)
        state()
for n in (5, 6, 7) * 40:
    usb(f'unplug {n}')
ok('after 400 rough events the two good ones remain', lambda p: len(p) == 2, 10)
for n in (1, 4):
    usb(f'unplug {n}')
ok('none left', lambda p: p == [])
ok('every transfer and buffer given back', lambda p: 'urbs:0 buffers:0' in open(W + '/log', errors='replace').read(), 25)
ok('service alive', lambda p: svc.poll() is None)
svc.terminate()
code = svc.wait(10)
text = open(W + '/log', errors='replace').read()
if 'ABUSE' in text or 'Sanitizer' in text or 'runtime error' in text:
    bad.append('memory')
    print(text[-1200:])
print('usb: ' + ('ok' if not bad else 'FAILED ' + '; '.join(bad)))
sys.exit(bool(bad))
