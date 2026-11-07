# RemoteInput (development tool)

An F4SE plugin for the test instances (Dev, NG and AE benches) that lets a test driver press keys, type text and
run console commands in Fallout 4 **while the game window is in the background**, so the person at the PC can keep
working in other windows. Not a mod: never ship it.

Windows sends raw keyboard input only to the foreground window (the game registers no `RIDEV_INPUTSINK`), so keys
from outside can not reach a background game. RemoteInput writes the engine's own keyboard state instead (the bytes
`BSPCKeyboardDevice::ProcessWinPCRawInput` writes; `Poll` turns them into `ButtonEvent`s every frame), adds text
through `BSInputEventQueue::AddCharEvent` and runs `Console::ExecuteCommand`. Details and addresses: `src/main.cpp`.

The game must keep running in the background: `[General] bAlwaysActive=1` in the profile's `Fallout4.ini`.

## Pipe protocol

`\\.\pipe\fo4ri-<game process id>`, local clients only, any number at once; UTF-8 lines, every request gets one reply
line (`ok ...` / `err ...`).

| request | does |
|---|---|
| `ping` | `ok RemoteInput 1.1.0 keyboard ready` (`none` before the game made its keyboard device) |
| `key <vk> [hold ms]` | key down, wait (default 80 ms), key up |
| `down <vk>`, `up <vk>` | hold / release; keys a client still holds are released when it disconnects |
| `release` | release every key this client holds |
| `text <utf-8 text>` | typed characters (console line, search fields); 8 per frame - the engine queue drops the rest of a longer burst |
| `cmd <console command>` | runs it like the console (the console need not be open); `ok pending` if it is still running after 5 s (`load` from the main menu) |
| `menu <name>` | `ok open` / `ok closed` (Console, MainMenu, LoadingMenu, HUDMenu, MessageBoxMenu, ...) |

Virtual keys as the engine stores them: F1 = 112, the console key = 0xC0, Shift / Ctrl / Alt = their left codes
0xA0 / 0xA2 / 0xA4.

## Start in the background

`tools/launch.py` starts a bench through its MO2 with `FO4RI_START_BACKGROUND=1`; then, whenever the game takes the
focus, the plugin gives it back to the window that was in front, until 15 s after the first save load (at most
`RemoteInput.ini` `iStartInBackgroundSeconds`, 300). The game stays open behind that window. A game started any other
way is left alone.

## Checked 2026-11-07

Dev instance (OG 1.10.163) and the AE bench (1.11.191), the game behind other windows the whole time (in front 1-4
times for 6-49 ms at start, each time given back): `launch.py --load`, `cmd`, the console key + an 83-character
`text` + Enter, the same with the game minimized, `menu`, and `fo4drive grab` of the window behind others. NG uses
the OG/NG DLL (NG ids checked in the NG exe, not run on the NG bench yet).

## Use

```
python tools/build.py [--ae | --all]     # build/vs (OG 1.10.163 + NG 1.10.984), build/ae (AE 1.11.x)
python tools/deploy.py dev|ng|ae         # MO2 mod "Remote Input (dev)" on a bench (game and MO2 closed)
python tools/launch.py dev|ng|ae [--load [save]]   # start in the background, wait for the menu / the load
                                         # (--load alone: Continue by E once a second till the load starts -
                                         #  also OKs the missing-content box; --load NAME: console load)
python tools/ri.py ping                  # client; also: key f1, key grave, text "...", cmd "...", menu Console
python tools/ri.py cmd qqq               # quit the game
```

`tools/ri.py` is also a library (`ri.Client().send('key 112')`); `..\tools\fo4drive.py` uses it by itself when the
game serves the pipe (key, type, cmd, hold, press, release without focus; `grab` captures the game window behind
others with PrintWindow). Libraries: the Nearest Quest Tracker submodules (alandtse/CommonLibF4 fork,
libxse/commonlibf4).

License: The Unlicense.
