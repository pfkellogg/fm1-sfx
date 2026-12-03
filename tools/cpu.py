"""cpu.py [bank]: BIG SCREEN SFX's processor cost in Joakim Eriksson's FM-1 emulator (FM1_STRICT: real cycles): the bank
picked over USB (program change), then 16 keys held at once (its heaviest case: 16 voices, 3 layers each); the clock is
lowered until the sound breaks up. Prints the lowest clock that keeps up, as a share of the FM-1's 240 MHz."""
import os, re, subprocess, sys, tempfile
EMU = os.path.expanduser('~/claude-apps/ref/fm1-emu/target/release/fm1-live')
FW = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'app', 'build', 'big-screen-sfx.fwsc')
bank = int(sys.argv[1]) if len(sys.argv) > 1 else 4
nkeys = int(sys.argv[2]) if len(sys.argv) > 2 else 16
WHITE = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26]

def run(mhz, ms):
    sends = [f'2500:C0{bank:02X}00'] + [f'{3000 + 20 * i}:90{53 + k:02X}64' for i, k in enumerate(WHITE[:nkeys])]
    with tempfile.TemporaryDirectory() as tmp:
        env = dict(os.environ, FM1_STRICT='1', FM1_NO_PLAY='1', FM1_USB_SEND=';'.join(sends), FM1_USB_WAV=f'{tmp}/u.raw')
        r = subprocess.run([EMU, '--fwsc', FW, '--mhz', str(mhz), '--usb', '--shot', str(ms)], env=env, capture_output=True,
                           text=True, timeout=1200, cwd=tmp)
        m = re.search(r'starved: (\d+)', r.stdout)
        return int(m[1]) if m else None

def held(mhz):
    a, b = run(mhz, 3800), run(mhz, 6300)
    return None if a is None or b is None else b - a

lo, hi = 20, 240
if os.environ.get('ONLY240'):
    print(f'bank {bank}, {nkeys} keys, 240 MHz: breakups while held', held(240)); sys.exit()
h = held(240)
print('240 MHz: breakups while held', h, flush=True)
if h is not None and h < 3:
    while hi - lo > 6:
        mid = (lo + hi) // 2
        h = held(mid)
        print(f'  {mid} MHz: {h}', flush=True)
        hi, lo = (mid, lo) if h is not None and h < 3 else (hi, mid)
    print(f'bank {bank}: keeps up from {hi} MHz = {round(100 * hi / 240)}% of the FM-1')
