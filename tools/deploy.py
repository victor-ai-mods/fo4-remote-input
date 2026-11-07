"""
Раскладка RemoteInput.dll на стенды (только при закрытых игре и MO2 стенда: DLL занята, пока игра работает, а MO2
переписывает modlist.txt при выходе). Основная игра (D:\\Games\\Fallout 4) — НЕ цель: это инструмент для стендов.

    python tools/deploy.py dev             — Dev-инстанс OG 1.10.163: MO2-мод «Remote Input (dev)» в
                                             D:\\Games\\MO2 Fallout 4 Dev, включён в профиле «Scrip Hounds»
    python tools/deploy.py ng              — стенд NG 1.10.984 (DLL та же, build/vs), профиль «Nearest Quest Tracker»
    python tools/deploy.py ae              — стенд AE 1.11.x (build/ae), профиль «Nearest Quest Tracker»
    --profile ИМЯ (можно несколько раз)    — другие профили вместо профиля по умолчанию
    --remove                               — убрать мод из профилей (папка мода остаётся)

Без [General] bAlwaysActive=1 в Fallout4.ini профиля игра в фоне спит — скрипт предупреждает.
Лог в игре: <Мои документы>\\My Games\\Fallout4\\F4SE\\RemoteInput.log (строка «listening on \\\\.\\pipe\\fo4ri-<pid>»).
Перезаписываемое сначала уезжает в <MO2>\\Backup.
"""

import argparse
import datetime
import os
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DLL = 'RemoteInput.dll'
MOD_NAME = 'Remote Input (dev)'
TARGETS = {
    'dev': {'mo2': r'D:\Games\MO2 Fallout 4 Dev', 'build': 'vs', 'profiles': ['Scrip Hounds']},
    'ng': {'mo2': r'D:\Games\MO2 Fallout 4 NG', 'build': 'vs', 'profiles': ['Nearest Quest Tracker']},
    'ae': {'mo2': r'D:\Games\MO2 Fallout 4 AE', 'build': 'ae', 'profiles': ['Nearest Quest Tracker']},
}


def running(image):
    out = os.popen('tasklist /FI "IMAGENAME eq %s" /NH' % image).read()
    return image.lower() in out.lower()


def backup(root, path):
    if not os.path.exists(path):
        return
    stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
    target_dir = os.path.join(root, 'Backup')
    os.makedirs(target_dir, exist_ok=True)
    shutil.copy2(path, os.path.join(target_dir, '%s.%s.bak' % (os.path.basename(path), stamp)))


def set_modlist(root, profile, enabled):
    path = os.path.join(root, 'profiles', profile, 'modlist.txt')
    with open(path, encoding='utf-8-sig') as f:
        lines = f.read().splitlines()
    kept = [ln for ln in lines if ln[1:] != MOD_NAME]
    if enabled:
        at = 1 if kept and kept[0].startswith('#') else 0
        kept.insert(at, '+' + MOD_NAME)
    if kept != lines:
        backup(root, path)
        with open(path, 'w', encoding='utf-8', newline='\r\n') as f:
            f.write('\n'.join(kept) + '\n')
    return kept != lines


def always_active(root, profile):
    path = os.path.join(root, 'profiles', profile, 'Fallout4.ini')
    try:
        text = open(path, encoding='utf-8', errors='replace').read().lower()
    except OSError:
        return False
    return 'balwaysactive=1' in text.replace(' ', '')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('target', choices=sorted(TARGETS))
    ap.add_argument('--profile', action='append')
    ap.add_argument('--remove', action='store_true')
    args = ap.parse_args()
    target = TARGETS[args.target]
    root = target['mo2']
    profiles = args.profile or target['profiles']
    if running('Fallout4.exe') or running('ModOrganizer.exe'):
        sys.exit('закройте игру и MO2 стенда (DLL занята, MO2 переписывает modlist.txt при выходе)')
    for profile in profiles:
        if not os.path.isdir(os.path.join(root, 'profiles', profile)):
            sys.exit('нет профиля %s в %s' % (profile, root))

    if args.remove:
        for profile in profiles:
            print('%s: %s' % (profile, 'мод выключен' if set_modlist(root, profile, False) else 'мода не было'))
        return

    source = os.path.join(ROOT, 'build', target['build'], 'Release', DLL)
    if not os.path.exists(source):
        sys.exit('нет %s — сначала python tools/build.py%s' % (source, ' --ae' if target['build'] == 'ae' else ''))
    plugins = os.path.join(root, 'mods', MOD_NAME, 'F4SE', 'Plugins')
    os.makedirs(plugins, exist_ok=True)
    dest = os.path.join(plugins, DLL)
    backup(root, dest)
    shutil.copy2(source, dest)
    print('DLL:', dest)
    ini = os.path.join(plugins, 'RemoteInput.ini')
    if not os.path.exists(ini):                 # kept if already there: the bench's own setting
        shutil.copy2(os.path.join(ROOT, 'RemoteInput.ini'), ini)
        print('ini:', ini)
    for profile in profiles:
        changed = set_modlist(root, profile, True)
        note = '' if always_active(root, profile) else ' — НЕТ bAlwaysActive=1 в Fallout4.ini: в фоне игра будет спать'
        print('%s: %s%s' % (profile, 'мод включён' if changed else 'мод уже включён', note))


if __name__ == '__main__':
    main()
