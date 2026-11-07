"""
Сборка Release-DLL (CMake из VS 18, vcpkg из VS):

    python tools/build.py          — OG 1.10.163 + NG 1.10.984: build/vs/Release/RemoteInput.dll
    python tools/build.py --ae     — AE 1.11.x: build/ae/Release/RemoteInput.dll
    python tools/build.py --all    — обе

Тяжёлая сборка при запущенной игре — через ограничитель:
    python -I ..\\fo4-ncr-mercs\\tools\\run_limited.py --mem 4 --cpu 50 -- python -I tools\\build.py --all
"""

import argparse
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VS = r'C:\Program Files\Microsoft Visual Studio\18\Enterprise'
CMAKE = os.path.join(VS, r'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe')
VCPKG = os.environ.get('VCPKG_ROOT') or os.path.join(VS, r'VC\vcpkg')


def run(args):
    print('>', ' '.join(os.path.basename(a) if i == 0 else a for i, a in enumerate(args)))
    result = subprocess.run(args, cwd=ROOT, env=dict(os.environ, VCPKG_ROOT=VCPKG))
    if result.returncode:
        sys.exit('ошибка: код %d' % result.returncode)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ae', action='store_true', help='DLL для AE 1.11.x (libxse/commonlibf4, build/ae)')
    ap.add_argument('--all', action='store_true', help='обе DLL')
    args = ap.parse_args()
    extern = os.path.join(os.path.dirname(ROOT), 'fo4-nearest-quest-tracker', 'f4se_plugin', 'extern')
    if not os.path.exists(os.path.join(extern, 'CommonLibF4', 'CommonLibF4', 'CMakeLists.txt')):
        sys.exit('нет сабмодулей Nearest Quest Tracker (%s) - git submodule update --init --recursive' % extern)
    builds = [('vs', 'release'), ('ae', 'ae-release')] if args.all else [('ae', 'ae-release') if args.ae else ('vs', 'release')]
    for configure, build in builds:
        run([CMAKE, '--preset', configure])
        run([CMAKE, '--build', '--preset', build])
        print('готово:', os.path.join(ROOT, 'build', configure, 'Release', 'RemoteInput.dll'))


if __name__ == '__main__':
    main()
