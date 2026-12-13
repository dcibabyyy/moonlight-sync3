#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The whole service against a real Sunshine: pair, list, play, touch, gamepad,
hide, lose the PC, come back. Runs in its own network namespace (e2e.sh)."""
import array, base64, json, os, secrets, shutil, ssl, subprocess, sys, time, urllib.parse, urllib.request

OUT = os.environ['OUT']
W = os.environ.get('E2E_DIR', '/tmp/ml-e2e')
PC = '10.77.0.1'
WEB_USER, WEB_PASSWORD = 'test', secrets.token_hex(8)     # for this throw-away Sunshine only
procs, failures = [], []
for name in ('WAYLAND_DISPLAY', 'PULSE_SERVER'):     # nothing may appear on the owner's own desktop
    os.environ.pop(name, None)


def run(args, log, env=None, **kw):
    e = dict(os.environ, DISPLAY=':77', HOME=W + '/home', XDG_RUNTIME_DIR=W + '/xdg', **(env or {}))
    p = subprocess.Popen(args, stdout=open(f'{W}/{log}', 'ab'), stderr=subprocess.STDOUT, env=e, **kw)
    procs.append(p)
    return p


def get(path, **q):
    url = f'http://127.0.0.1:47811/{path}?' + urllib.parse.urlencode(q)
    return json.loads(urllib.request.urlopen(url, timeout=5).read() or b'{}')


def state(front=1):
    return get('state', front=front)


def wait(what, seconds, test, front=1):
    end = time.time() + seconds
    while time.time() < end:
        s = state(front)
        if test(s):
            return s
        time.sleep(0.25)
    failures.append(what)
    print(f'FAIL {what}\n     {json.dumps(state(front))[:1500]}')
    return state(front)


def ok(what, value):
    print(('ok   ' if value else 'FAIL ') + what, flush=True)
    if not value:
        failures.append(what)


def idle(s):
    return s['job'] == ''


def text(name):
    with open(f'{W}/{name}', errors='replace') as f:
        return f.read()


def job(path, seconds=20, **q):
    n = state()['msgn']
    ok(f'{path} accepted', get(path, **q).get('ok') == 1)
    s = wait(f'{path} finished', seconds, idle)
    return s, (s['msg'] if s['msgn'] != n else '')


def sunshine():
    return run(['sunshine', W + '/sun/sunshine.conf'], 'sunshine.log')


def web(method, body=None, path='pin'):
    """Sunshine's page where the owner types the PIN."""
    tls = ssl._create_unverified_context()
    r = urllib.request.Request('https://127.0.0.1:47990/api/' + path, method=method,
                               data=json.dumps(body).encode() if body else None,
                               headers={'Content-Type': 'application/json', 'Authorization': 'Basic ' +
                                        base64.b64encode(f'{WEB_USER}:{WEB_PASSWORD}'.encode()).decode()})
    return json.loads(urllib.request.urlopen(r, timeout=20, context=tls).read())


def service():
    return run([OUT + '/moonlight', W + '/data', W + '/run'], 'run/moonlight.log', env={
        'LD_LIBRARY_PATH': OUT, 'FAKE_SCREEN_DIR': W + '/screen', 'FAKE_SOUND_FILE': W + '/sound.raw',
        'FAKE_USB': W + '/usb', 'ML_SOURCE_TOOL': W + '/srcvirtutility', 'ML_DRIVE': W + '/drive',
        'ML_CLIP': os.path.dirname(os.path.abspath(__file__)) + '/fixtures/clip.h264'})


def usb(line):
    if line.startswith('send'):         # a whole Xbox 360 report
        w = line.split()
        line = ' '.join(w + ['00'] * (22 - len(w)))
    with open(W + '/usb', 'w') as f:
        f.write(line + '\n')


def difference():
    """The closest of several looks: things move between the two pictures of one look."""
    return min(one_difference() for _ in range(8))


def one_difference():
    """How far the car's picture is from the PC's screen (0..255)."""
    from PIL import Image, ImageChops, ImageStat
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'nv12', '-s', '680x408',
                    '-i', W + '/screen/last.nv12', W + '/car.png'], check=True)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'x11grab', '-video_size', '1280x768', '-i', ':77',
                    '-frames:v', '1', W + '/pc.png'], check=True)
    a = Image.open(W + '/car.png').convert('RGB')
    b = Image.open(W + '/pc.png').convert('RGB').resize((680, 408))
    if sum(ImageStat.Stat(a).mean) < 60:
        return 255                      # black is not a picture
    return sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) / 3


def tone():
    """The pitch of the last second the car's sound card got."""
    with open(W + '/sound.raw', 'rb') as f:
        f.seek(-4 * 48000, 2)
        left = array.array('h', f.read())[0::2]
    return sum(1 for a, b in zip(left, left[1:]) if a < 0 <= b) if max(left) > 500 else 0


def pair(pin=None):
    ok('pair accepted', get('pair', i=0).get('ok') == 1)
    s = wait('a PIN is shown', 10, lambda s: len(s['pin']) == 4)
    time.sleep(0.5)
    asking = web('GET')['pairings']
    ok(f"one car asks for a PIN: {[a['name'] for a in asking]}", len(asking) == 1)
    if asking:
        web('POST', {'pairing_id': asking[0]['id'], 'pin': s['pin'] if pin is None else f"{(int(s['pin']) + 1) % 10000:04d}", 'name': 'Car'})
    return wait('pairing ended', 20, idle)


def main():
    shutil.rmtree(W, ignore_errors=True)
    for d in ('home', 'xdg', 'sun', 'data', 'run', 'screen', 'drive'):
        os.makedirs(f'{W}/{d}', mode=0o700)
    os.mkfifo(W + '/usb')
    with open(W + '/srcvirtutility', 'w') as f:
        f.write(f'#!/bin/sh\necho "$1" >> {W}/source.txt\n')
    os.chmod(W + '/srcvirtutility', 0o755)
    json.dump({'env': {}, 'apps': [{'name': 'Desktop'}, {'name': 'Café & <Race>', 'cmd': 'sleep 600'}]},
              open(W + '/sun/apps.json', 'w'))
    open(W + '/sun/sunshine.conf', 'w').write(f'''sunshine_name = TestPC
capture = x11
encoder = software
min_log_level = {os.environ.get('SUN_LOG', '0')}
file_apps = {W}/sun/apps.json
credentials_file = {W}/sun/creds.json
file_state = {W}/sun/state.json
pkey = {W}/sun/key.pem
cert = {W}/sun/cert.pem
log_path = {W}/sun/sunshine-own.log
system_tray = disabled
''')
    run(['Xvfb', ':77', '-screen', '0', '1280x768x24'], 'xvfb.log')
    time.sleep(1)
    run(['pulseaudio', '--exit-idle-time=-1', '-n', '-L', 'module-native-protocol-unix', '-L',
         'module-null-sink sink_name=out rate=48000', '--daemonize=no'], 'pulse.log')
    time.sleep(1)
    # Something that moves, something that stands still, and a tone.
    run(['ffplay', '-v', 'error', '-f', 'lavfi', '-i', 'testsrc2=s=1280x768:r=60', '-noborder', '-left', '0',
         '-top', '0'], 'ffplay.log')
    subprocess.run(['sunshine', W + '/sun/sunshine.conf', '--creds', WEB_USER, WEB_PASSWORD],
                   env=dict(os.environ, HOME=W + '/home'), stdout=subprocess.DEVNULL, check=True)
    sun = sunshine()
    svc = service()
    time.sleep(3)

    # --- a PC that does not exist, then the real one
    s, msg = job('add', home='10.77.0.9')
    ok('a dead address is explained: ' + msg, msg != '')
    s, msg = job('remove', i=0)
    ok('removed', s['hosts'] == [])
    s, msg = job('add', home='bad address;rm')
    ok('a wrong address is refused: ' + msg, 'not an address' in msg and s['hosts'] == [])
    s, msg = job('add', home=PC)
    ok('the PC is found: ' + msg, len(s['hosts']) == 1 and s['hosts'][0]['online'] == 1 and
       s['hosts'][0]['name'] == 'TestPC' and s['hosts'][0]['paired'] == 0)
    s, msg = job('apps', i=0)
    ok('no list before pairing: ' + msg, 'Pair' in msg)

    # --- pairing
    s = pair('wrong')
    ok('a wrong PIN fails: ' + s['msg'], s['hosts'][0]['paired'] == 0 and s['bad'] == 1 and s['pin'] == '')
    ok('pair accepted', get('pair', i=0).get('ok') == 1)
    wait('a PIN is shown', 10, lambda s: len(s['pin']) == 4)
    get('stop')
    s = wait('pairing cancelled', 10, idle)
    ok('cancel is said: ' + s['msg'], 'cancel' in s['msg'])
    ok('and Sunshine no longer asks', web('GET')['pairings'] == [])
    s = pair()
    ok('paired: ' + s['msg'], s['hosts'][0]['paired'] == 1 and s['bad'] == 0)
    ok('the key is private', oct(os.stat(W + '/data/key.pem').st_mode)[-3:] == '600')

    # --- the pairing survives a restart of the service
    svc.terminate()
    svc.wait()
    svc = service()
    time.sleep(1)
    s, msg = job('apps', i=0)
    ok('paired after a restart', s['hosts'][0]['paired'] == 1)
    ok('games: ' + str([a['title'] for a in s['apps']]), [a['title'] for a in s['apps']] == ['Desktop', 'Café & <Race>'])

    # --- play
    usb('plug 1 045e 028e ff 5d 1')
    wait('the gamepad is there', 5, lambda s: len(s['pads']) == 1)
    usb('send 1 00 14 00 00 00 00')
    game = s['apps'][1]['id']
    ok('launch accepted', get('launch', i=0, app=game).get('ok') == 1)
    s = wait('a picture', 30, lambda s: s['stream']['shown'] > 60)
    # A tone on the sound output Sunshine listens to.
    run(['ffmpeg', '-v', 'error', '-re', '-f', 'lavfi', '-i', 'sine=frequency=440:sample_rate=48000', '-ac', '2', '-f',
         'pulse', '-device', 'sink-sunshine-stereo', 'tone'], 'tone.log')
    ok('the game is named', s['playing'] == 'Café & <Race>')
    ok('window: ' + text('screen/window.txt').strip(), text('screen/window.txt').startswith('shown 60,70 680x408') and
       'touch:through' in text('screen/window.txt'))
    d = difference()
    ok(f'the car shows the PC (difference {d:.1f})', d < 8)
    t = time.time()
    a = state()['stream']
    time.sleep(5)
    b = wait('still playing', 1, lambda s: s['stream']['live'])['stream']
    fps = (b['shown'] - a['shown']) / (time.time() - t)
    ok(f"pictures a second: {fps:.1f}, errors {b['errors']}, late {b['skipped']}, p95 gap {b['pace']} ms",
       fps > 25 and b['errors'] == 0)
    ok(f"sound: {b['queued']} ms waiting, {b['underruns']} gaps, {b['dropped_ms']} ms dropped",
       b['sound'] == 1 and b['underruns'] <= 1)
    ok(f'the tone is heard: {tone()} Hz', abs(tone() - 440) < 3)
    ok('SYNC source attached', text('source.txt').split() == ['attach'])
    for q in ({'t': 'd', 'x': 400, 'y': 240}, {'t': 'm', 'x': 410, 'y': 250}, {'t': 'u'}, {'t': 'r', 'x': 5, 'y': 5}):
        get('touch', **q)
    get('key', vk=90)
    get('key', vk=13, alt=1)
    usb('send 1 00 14 00 10 00 00 ff 7f')
    time.sleep(0.6)
    s = state()
    ok('gamepad state', s['pads'][0]['b'] == 0x1000 and s['pads'][0]['lx'] == 32767)

    # --- what reached the PC
    time.sleep(0.5)
    got = text('sunshine.log')
    for what in ('keyCode [805A]', 'keyCode [800D]', 'x      [410]', 'button [03]', 'buttonFlags [00001000]'):
        ok('Sunshine got ' + what, what in got)
    at = subprocess.run(['xdotool', 'getmouselocation'], env=dict(os.environ, DISPLAY=':77'), capture_output=True,
                        text=True).stdout
    ok('the PC pointer follows the finger (5,5 of 800x480): ' + at.strip(), at.split()[:2] in (['x:7', 'y:7'], ['x:8', 'y:8']))

    # --- hidden, menu
    state(front=0)
    ok('leaving the app hides the picture at once', text('screen/window.txt').startswith('hidden'))
    state()
    time.sleep(0.3)
    ok('and it returns', text('screen/window.txt').startswith('shown'))
    get('menu', on=1)
    ok('the menu hides it', text('screen/window.txt').startswith('hidden'))
    get('menu', on=0)
    time.sleep(6)                       # no sign of life from the app
    ok('a dead app hides it', text('screen/window.txt').startswith('hidden'))

    # --- a mobile connection: 3 of 100 packets never arrive
    state()
    loss = ['-p', 'udp', '-m', 'statistic', '--mode', 'random', '--probability', '0.03', '-j', 'DROP']
    subprocess.run(['iptables', '-A', 'INPUT'] + loss, check=True)
    a = state()['stream']
    for _ in range(20):
        time.sleep(0.5)
        state()
    b = state()['stream']
    subprocess.run(['iptables', '-D', 'INPUT'] + loss, check=True)
    fps = (b['shown'] - a['shown']) / 10
    ok(f"3% of the packets lost: {fps:.1f} pictures a second, {b['errors'] - a['errors']} errors, "
       f"{b['underruns'] - a['underruns']} gaps in the sound", fps > 20 and b['live'] == 1)
    time.sleep(2)
    d = difference()
    ok(f'and the picture is whole again (difference {d:.1f})', d < 8)

    # --- the PC disappears and comes back
    state()
    sun.kill()
    sun.wait()
    s = wait('the loss is noticed', 30, lambda s: s['retry'] > 0)
    sun = sunshine()
    s = wait('the game is back', 40, lambda s: s['stream']['live'] and s['stream']['shown'] > 30)

    # --- stop, resume, leave with the gamepad, quit
    get('stop')
    s = wait('stopped', 15, idle)
    ok('the game still runs on the PC', s['hosts'][0]['app'] != 0)
    ok('SYNC source detached', text('source.txt').split()[-1] == 'detach' and
       not os.path.exists(W + '/run/source-attached'))
    running = s['hosts'][0]['app']
    other = [a['id'] for a in s['apps'] if a['id'] != running][0]
    s, msg = job('launch', i=0, app=other)
    ok('another game is refused: ' + msg, 'Quit it first' in msg)
    get('launch', i=0, app=running)
    wait('resumed', 30, lambda s: s['stream']['live'] and s['stream']['shown'] > 30)
    usb('send 1 00 14 30 03')
    s = wait('Start+Select+LB+RB leaves', 10, idle)
    get('launch', i=0, app=running)
    wait('resumed again', 30, lambda s: s['stream']['live'] and s['stream']['shown'] > 10)
    end = time.time() + 20              # the test build's limit is 8 s
    while time.time() < end and state(front=-1)['job'] != '':
        time.sleep(0.5)
    ok('a closed app ends the stream: ' + state(front=-1)['msg'], state(front=-1)['job'] == '')
    s, msg = job('quit', i=0)
    ok('quit ' + msg, s['hosts'][0]['app'] == 0)

    # --- quality change, car test, report
    get('set', fps=60, kbps=10000, full=1, sound=2)
    get('launch', i=0, app=game)
    wait('60 pictures a second', 30, lambda s: s['stream']['live'] and s['stream']['shown'] > 300)
    ok('full screen: ' + text('screen/window.txt').strip(), text('screen/window.txt').startswith('shown 0,0 800x480'))
    get('stop')
    wait('stopped', 15, idle)
    for delay in (0, 0.02, 0.05, 0.1, 0.3):     # Stop right after Play, at any moment
        get('launch', i=0, app=game)
        time.sleep(delay)
        get('stop')
        s = wait(f'stop {delay} s after play', 15, idle)
    get('set', sound=0)
    s, msg = job('check', 40, what='all')
    print('     ' + json.dumps(s['check']))
    ok('the car test', 'beeps' in s['check']['sound'] and '0 with' not in s['check']['video'] and
       'errors' not in s['check']['video'] and 'pictures' in s['check']['video'])
    s, msg = job('report')
    r = text('drive/Moonlight-report.txt')
    ok('report: ' + msg, 'stream=started' in r)
    ok('the report tells nothing private', PC not in r and 'TestPC' not in r and 'Race' not in r and 'BEGIN' not in r)

    # --- the PC forgets the car
    web('POST', {}, 'clients/unpair-all')
    s, msg = job('apps', i=0)
    ok('forgotten by the PC: ' + msg, 'Pair' in msg and s['hosts'][0]['paired'] == 0)
    s = pair()
    ok('paired again', s['hosts'][0]['paired'] == 1)
    sun.kill()
    sun.wait()
    os.unlink(W + '/sun/state.json')    # Sunshine reinstalled: a new identity at the same address
    sun = sunshine()
    time.sleep(3)
    s, msg = job('apps', i=0)
    ok('a reinstalled Sunshine: ' + msg, 'add it again' in msg)
    job('remove', i=0)
    job('add', home=PC)
    s = pair()
    ok('added and paired again', s['hosts'][0]['paired'] == 1)
    usb('unplug 1')
    wait('gamepad gone', 5, lambda s: s['pads'] == [])
    ok('the service never died', svc.poll() is None)
    svc.terminate()
    svc.wait()
    log = text('run/moonlight.log')
    ok('no abuse of the car libraries', 'ABUSE' not in log and 'Sanitizer' not in log and
       not any('runtime error' in l and not l.startswith('/work/dl/') for l in log.splitlines()))
    ok('everything given back', all('live:0 codec:0' in l for l in log.splitlines() if 'fake_dce=' in l) and
       all('contexts:0 windows:0' in l for l in log.splitlines() if 'fake_screen=' in l))


try:
    main()
finally:
    for p in reversed(procs):
        if p.poll() is None:
            p.kill()
print('e2e: ' + ('ok' if not failures else f'{len(failures)} FAILED: ' + '; '.join(failures)))
sys.exit(bool(failures))
