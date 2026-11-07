"""
Запуск стенда в фоне для автотестов (fo4drive / ri.py): игра стартует позади текущего окна и не отбирает фокус
(RemoteInput: FO4RI_START_BACKGROUND=1 — до 15 с после первой загрузки сейва).

    python tools/launch.py dev|ng|ae [--profile ИМЯ] [--load [ИМЯ_СЕЙВА]]

--load без имени — самый новый сейв (LocalSaves: profiles\\<профиль>\\saves, иначе My Games\\Fallout4\\Saves):
«Продолжить» главного меню, E раз в секунду, пока не пойдёт загрузка (Victor 2026-11-07: так не нужно ловить
тайминги — экран «Press any button» принимает нажатия не сразу после открытия MainMenu); заодно E закрывает
окно «нужны материалы, которых уже нет» (OK). --load ИМЯ — консольная команда load, E — только на такое окно.
Скрипт ждёт канал, главное меню и (с --load) конец загрузки, печатает pid игры. Закрыть игру: python tools/ri.py cmd qqq.
"""

import argparse
import glob
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ri  # noqa: E402

MO2 = {'dev': (r'D:\Games\MO2 Fallout 4 Dev', 'Scrip Hounds'),
       'ng': (r'D:\Games\MO2 Fallout 4 NG', 'Nearest Quest Tracker'),
       'ae': (r'D:\Games\MO2 Fallout 4 AE', 'Nearest Quest Tracker')}
MY_GAMES_SAVES = os.path.expandvars(r'%USERPROFILE%\OneDrive\Документы\My Games\Fallout4\Saves')


def running(image):
    out = os.popen('tasklist /FI "IMAGENAME eq %s" /NH' % image).read()
    return image.lower() in out.lower()


def wait(pred, seconds, step=0.5):
    end = time.time() + seconds
    while time.time() < end:
        if pred():
            return True
        time.sleep(step)
    return False


def latest_save(root, profile):
    settings = os.path.join(root, 'profiles', profile, 'settings.ini')
    local = 'localsaves=true' in open(settings, encoding='utf-8', errors='replace').read().lower().replace(' ', '')
    folder = os.path.join(root, 'profiles', profile, 'saves') if local else MY_GAMES_SAVES
    saves = glob.glob(os.path.join(folder, '*.fos'))
    if not saves:
        sys.exit('нет сейвов в %s' % folder)
    return os.path.splitext(os.path.basename(max(saves, key=os.path.getmtime)))[0]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('target', choices=sorted(MO2))
    ap.add_argument('--profile')
    ap.add_argument('--load', nargs='?', const='', default=None)
    args = ap.parse_args()
    root, profile = MO2[args.target]
    profile = args.profile or profile
    if running('Fallout4.exe'):
        sys.exit('игра уже запущена')
    before = set(ri.find_pipes())
    env = dict(os.environ, FO4RI_START_BACKGROUND='1')
    subprocess.Popen([os.path.join(root, 'ModOrganizer.exe'), '-p', profile, 'moshortcut://:F4SE'], env=env,
                     creationflags=subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP)
    start = time.time()
    if not wait(lambda: set(ri.find_pipes()) - before, 120):
        sys.exit('RemoteInput не ответил за 120 с (мод «Remote Input (dev)» включён? RemoteInput.log)')
    pid = (set(ri.find_pipes()) - before).pop()
    client = ri.Client(pid)
    print('pid %d: %s' % (pid, client.send('ping')))
    if not wait(lambda: client.send('menu MainMenu') == 'ok open', 180):
        sys.exit('главное меню не открылось за 180 с')
    print('%.0f s: главное меню' % (time.time() - start))
    if args.load is not None:
        if args.load:                                   # a named save: the console's load
            time.sleep(2)
            print('load "%s": %s' % (args.load, client.send('cmd load "%s"' % args.load)))
        else:                                           # the newest: Continue, as Victor does it (2026-11-07)
            print('Continue (newest save: %s)' % latest_save(root, profile))
        # E once a second till the load starts (Victor: no timings to follow): «Press any button», Continue and
        # its confirmation, the «content no longer present» box (OK = E); never once the loading screen is up -
        # in the game E is Activate
        presses = 0
        while time.time() - start < 300:
            if client.send('menu LoadingMenu') == 'ok open' or client.send('menu HUDMenu') == 'ok open':
                break
            if not args.load or client.send('menu MessageBoxMenu') == 'ok open':
                client.send('key 69')                   # E
                presses += 1
            time.sleep(1.0)
        print('%.0f s: загрузка пошла (E нажата %d раз)' % (time.time() - start, presses))
        loaded = wait(lambda: client.send('menu MainMenu') == 'ok closed' and client.send('menu LoadingMenu') == 'ok closed'
                      and client.send('menu HUDMenu') == 'ok open', 180)
        print('%.0f s: %s' % (time.time() - start, 'сейв загружен' if loaded else 'сейв НЕ загрузился за 180 с'))
    client.close()


if __name__ == '__main__':
    main()
