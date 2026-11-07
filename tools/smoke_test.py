"""Smoke test of RemoteInput on a bench (game and MO2 closed first): launch.py --load, then through fo4drive in the
background: cmd, the console key + a long typed command (window shown, then minimized), grab of the window behind
others; reports every moment the game was in front. Needs Nearest Quest Tracker in the profile (its
NQT_Native.Log writes the marker lines this test looks for). Usage: python tools/smoke_test.py dev|ae|ng
Leaves the game running: python tools/ri.py cmd qqq."""
import ctypes
import ctypes.wintypes as W
import os
import subprocess
import sys
import threading
import time

u32 = ctypes.windll.user32
k32 = ctypes.windll.kernel32
TARGET = sys.argv[1]
EXE = {'ae': r'D:\Games\F4_AE\Fallout4.exe', 'dev': r'D:\Games\Fallout 4 Dev\Fallout4.exe',
       'ng': r'D:\Games\Fallout 4 NG\Fallout4.exe'}[TARGET]
F4SE = os.path.expandvars(r'%USERPROFILE%\OneDrive\Документы\My Games\Fallout4\F4SE')
NQT_LOG = os.path.join(F4SE, 'NearestQuestTracker.log')
RI_LOG = os.path.join(F4SE, 'RemoteInput.log')
TOOLS = r'D:\Work\vs_projects\fallout4\fo4-remote-input\tools'
DRIVE = r'D:\Work\vs_projects\fallout4\tools\fo4drive.py'
ENV = dict(os.environ, FO4DRIVE_EXE=EXE)
START = time.time()


def read(path):
    try:
        return open(path, encoding='utf-8', errors='replace').read()
    except OSError:
        return ''


def wait(pred, seconds, step=0.25):
    end = time.time() + seconds
    while time.time() < end:
        if pred():
            return True
        time.sleep(step)
    return False


def drive(*args):
    out = subprocess.run([sys.executable, '-I', DRIVE] + list(args), env=ENV, capture_output=True, text=True)
    lines = [ln for ln in (out.stdout + out.stderr).splitlines() if not ln.startswith('background mode')]
    print('  fo4drive %s -> %s' % (' '.join(args)[:60], '; '.join(lines)[-300:] or 'ok'))
    return out.returncode == 0


def image_of_foreground():
    p = W.DWORD()
    u32.GetWindowThreadProcessId(u32.GetForegroundWindow(), ctypes.byref(p))
    hp = k32.OpenProcess(0x1000, False, p.value)
    if not hp:
        return ''
    buf = ctypes.create_unicode_buffer(520)
    n = W.DWORD(520)
    k32.QueryFullProcessImageNameW(hp, 0, buf, ctypes.byref(n))
    k32.CloseHandle(hp)
    return buf.value.lower()


FG = {'spells': [], 'stop': False}


def watch():
    last = None
    while not FG['stop']:
        front = image_of_foreground() == EXE.lower()
        now = time.time() - START
        if front and last is None:
            last = now
        if not front and last is not None:
            FG['spells'].append((round(last, 2), round(now - last, 3)))
            last = None
        time.sleep(0.005)


def typed_test(tag):
    stamp = time.strftime('%H%M%S')
    text = 'cgf "NQT_Native.Log" "RI5 %s %s - a line much longer than thirty characters"' % (tag, stamp)
    drive('key', 'grave', 'wait', '1.5', 'type', text, 'wait', '0.5', 'key', 'enter', 'wait', '1', 'key', 'grave')
    ok = wait(lambda: 'RI5 %s %s - a line much longer' % (tag, stamp) in read(NQT_LOG), 5)
    print('  %d-char typed command ran (%s): %s' % (len(text), tag, ok))


def main():
    threading.Thread(target=watch, daemon=True).start()
    out = subprocess.run([sys.executable, '-I', os.path.join(TOOLS, 'launch.py'), TARGET, '--load'], capture_output=True, text=True)
    print(out.stdout.strip(), out.stderr.strip())
    time.sleep(5)
    stamp = time.strftime('%H%M%S')
    drive('cmd', 'cgf "NQT_Native.Log" "RI5 cmd %s"' % stamp)
    print('  cmd ran:', wait(lambda: 'RI5 cmd ' + stamp in read(NQT_LOG), 5))
    typed_test('shown')
    drive('grab', 'ri_%s_bg' % TARGET)
    drive('minimize')
    typed_test('minimized')
    drive('show')
    FG['stop'] = True
    print('game in front (start s, length s):', FG['spells'])
    print([ln.split('] ')[-1] for ln in read(RI_LOG).splitlines() if 'background' in ln])


if __name__ == '__main__':
    main()
