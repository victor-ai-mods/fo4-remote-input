# RemoteInput (development tool)

An F4SE plugin for the test instances (Dev, NG and AE benches) that lets a test driver press keys, type text and
run console commands in Fallout 4 **while the game window is in the background**. Not a mod: never ship it.

Windows sends raw keyboard input only to the foreground window (the game registers no `RIDEV_INPUTSINK`), so keys
from outside can not reach a background game. RemoteInput writes the engine's own keyboard state instead (the bytes
`BSPCKeyboardDevice::ProcessWinPCRawInput` writes; `Poll` turns them into `ButtonEvent`s every frame), adds text
through `BSInputEventQueue::AddCharEvent` and runs `Console::ExecuteCommand`. Details and addresses: `src/main.cpp`.

The game must keep running in the background: `[General] bAlwaysActive=1` in the profile's `Fallout4.ini`.

## Pipe protocol

`\\.\pipe\fo4ri-<game process id>`, local clients only, UTF-8 lines; every request gets one reply line
(`ok ...` / `err ...`).

| request | does |
|---|---|
| `ping` | `ok RemoteInput 1.0.0 keyboard ready` |
| `key <vk> [hold ms]` | key down, wait (default 80 ms), key up |
| `down <vk>`, `up <vk>` | hold / release; keys still held are released when the client disconnects |
| `release` | release every held key |
| `text <utf-8 text>` | typed characters (console line, search fields) |
| `cmd <console command>` | runs it like the console (the console need not be open) |

Virtual keys as the engine stores them: F1 = 112, the console key = 0xC0, Shift / Ctrl / Alt = their left codes
0xA0 / 0xA2 / 0xA4.

Checked 2026-11-07 on the Dev instance (1.10.163), game minimized: keys through the start screen, main menu and
the load confirmation, `cmd`. With the window visible but not focused also the console key + `text` + Enter.
**`text` does not reach a minimized game** (keys and `cmd` do): keep the window open behind others for typing.

## Use

```
python tools/build.py [--ae | --all]     # build/vs (OG 1.10.163 + NG 1.10.984), build/ae (AE 1.11.x)
python tools/deploy.py dev|ng|ae         # MO2 mod "Remote Input (dev)" on a bench (game and MO2 closed)
python tools/ri.py ping                  # client; also: key f1, key grave, text "...", cmd "..."
```

`tools/ri.py` is also a library (`ri.Client().send('key 112')`); `..\tools\fo4drive.py` uses it when the game
serves the pipe. Libraries: the Nearest Quest Tracker submodules (alandtse/CommonLibF4 fork, libxse/commonlibf4).

License: The Unlicense.
