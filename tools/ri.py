"""Client of RemoteInput.dll: requests to the game through \\\\.\\pipe\\fo4ri-<pid>, the game window may stay in the background.

  python ri.py [--pid N] ping
  python ri.py key <vk> [hold_ms]          down, wait, up (default hold 80 ms)
  python ri.py down <vk> | up <vk>        release: lift every key this connection holds (one connection per call)
  python ri.py text "TEXT"                 typed characters (console line, search fields)
  python ri.py cmd "CONSOLE COMMAND"       runs it as the console does, the console need not be open
Virtual keys: numbers (112 or 0x70) or names from VK below (f1, grave, enter, lshift...).

As a library: Client().send('ping') -> 'ok ...'; find_pipes() lists the running games' pipes.
"""
import os
import sys

PIPE_DIR = '\\\\.\\pipe\\'
PREFIX = 'fo4ri-'

VK = {'backspace': 0x08, 'tab': 0x09, 'enter': 0x0D, 'esc': 0x1B, 'space': 0x20, 'pageup': 0x21, 'pagedown': 0x22,
      'end': 0x23, 'home': 0x24, 'left': 0x25, 'up': 0x26, 'right': 0x27, 'down': 0x28, 'insert': 0x2D,
      'delete': 0x2E, 'lshift': 0xA0, 'rshift': 0xA1, 'lctrl': 0xA2, 'rctrl': 0xA3, 'lalt': 0xA4, 'ralt': 0xA5,
      'shift': 0xA0, 'ctrl': 0xA2, 'alt': 0xA4, 'grave': 0xC0, 'minus': 0xBD, 'equals': 0xBB, 'lbracket': 0xDB,
      'rbracket': 0xDD, 'semicolon': 0xBA, 'quote': 0xDE, 'comma': 0xBC, 'period': 0xBE, 'slash': 0xBF,
      'backslash': 0xDC, 'printscreen': 0x2C}
VK.update({'f%d' % i: 0x6F + i for i in range(1, 13)})
VK.update({c: ord(c.upper()) for c in 'abcdefghijklmnopqrstuvwxyz0123456789'})
VK.update({'num%d' % i: 0x60 + i for i in range(10)})


def vk_code(name):
    """'f1' / 'grave' / '112' / '0x70' -> virtual key code"""
    key = str(name).lower()
    if key in VK:
        return VK[key]
    return int(key, 0)


def find_pipes():
    """pids of the games that serve RemoteInput now"""
    try:
        names = os.listdir(PIPE_DIR)
    except OSError:
        return []
    return [int(n[len(PREFIX):]) for n in names if n.startswith(PREFIX) and n[len(PREFIX):].isdigit()]


class Client:
    def __init__(self, pid=None):
        pids = [pid] if pid else find_pipes()
        if not pids:
            raise RuntimeError('no game serves RemoteInput (is RemoteInput.dll loaded? RemoteInput.log)')
        if len(pids) > 1:
            raise RuntimeError('several games serve RemoteInput: %s - pass pid' % pids)
        self.pid = pids[0]
        self.pipe = open(PIPE_DIR + PREFIX + str(self.pid), 'r+b', buffering=0)

    def send(self, line):
        self.pipe.write(line.encode('utf-8') + b'\n')
        reply = b''
        while not reply.endswith(b'\n'):
            chunk = self.pipe.read(1)
            if not chunk:
                raise RuntimeError('the game closed the pipe')
            reply += chunk
        return reply.decode('utf-8').rstrip('\r\n')

    def close(self):
        self.pipe.close()


def main(argv):
    pid = None
    if len(argv) >= 2 and argv[0] == '--pid':
        pid = int(argv[1])
        argv = argv[2:]
    if not argv:
        sys.exit(__doc__)
    verb, rest = argv[0], argv[1:]
    if verb in ('key', 'down', 'up') and rest:
        rest = [str(vk_code(rest[0]))] + rest[1:]
    client = Client(pid)
    try:
        reply = client.send(' '.join([verb] + rest))
    finally:
        client.close()
    print(reply)
    return 0 if reply.startswith('ok') else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
