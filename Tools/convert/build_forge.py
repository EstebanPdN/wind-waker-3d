"""Add the Wind Waker packer to a separate local copy of Forge 3DS Converter for macOS."""
import argparse
import hashlib
import json
from pathlib import Path
import plistlib
import shutil
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TITLE = 'Forge 3DS Converter - Wind Waker'
PORT = dict(name='The Wind Waker', system='GameCube', input='ISO', extensions=['iso'],
            support='USA (GZLE01) or Europe (GZLP01) · GameCube revision 0',
            output='data.waker', sd='/3ds/WindWaker/', extra='Use the matching USA or PAL build.',
            logo='art/waker-title.svg', art='art/waker-sea.png')


def patch(file, before, after):
    text = file.read_text()
    if text.count(before) != 1:
        raise ValueError('Unexpected format: ' + file.name)
    file.write_text(text.replace(before, after))


def run(*args):
    subprocess.run(args, check=True)


def adapt(app, backend):
    ports = app / 'ports.json'
    existing = json.loads(ports.read_text())
    if 'windwaker' in existing or not {'zeldatp', 'worms', 'mk64', 'sm64ds'} <= set(existing):
        raise ValueError('Expected Forge 3DS Converter 2.1.0')
    ports.write_text(json.dumps({'windwaker': PORT, **existing}, indent=2, ensure_ascii=False))
    main = app / 'main.cjs'
    patch(main, "app.commandLine.appendSwitch('lang', 'en-US')",
          f"app.setName('{TITLE}')\nconst home = path.join(app.getPath('appData'), app.getName())\n"
          "fs.mkdirSync(home,{recursive:true})\napp.setPath('userData', home)\n"
          "app.commandLine.appendSwitch('lang', 'en-US')")
    patch(main, 'updateCheck = updater.check(app.getVersion())', 'updateCheck = Promise.resolve(null)')
    patch(main, 'width:530,height:480', 'width:650,height:480')
    patch(main, 'send({done:true, bytes:complete.bytes})',
          'send({done:true, bytes:complete.bytes, region:complete.region})')
    patch(app / 'ui/ui.js', "done ? 'Game data verified' : port.support",
          "done ? (event.region ? 'Game data verified · Use the ' + event.region + ' build' : 'Game data verified') : port.support")
    patch(main, 'Forge Store · 3DS ROM Converter', TITLE)
    patch(main, "ipcMain.handle('version', () => app.getVersion())",
          "ipcMain.handle('version', () => app.getVersion() + ' · LOCAL')")
    patch(app / 'ui/index.html', 'Forge Store · 3DS ROM Converter', TITLE)
    patch(app / 'ui/ui.js', "icon.src = 'art/' + id + '.webp'",
          "icon.src = id === 'windwaker' ? 'art/waker.svg' : 'art/' + id + '.webp'")
    with (app / 'ui/style.css').open('a') as f:
        f.write("""
.tile{grid-template-rows:68px 38px 14px;align-items:center}
body[data-port=windwaker]{--accent:#81e6db;--tint:#155567}
body[data-port=windwaker] #logo{max-height:92px;max-width:302px}
body[data-port=windwaker] #artwrap img{object-position:50% 59%}
body[data-port=windwaker] header:after{background:linear-gradient(90deg,#071b38aa,transparent 75%),linear-gradient(0deg,#071b3899,transparent 75%)}
""")
    art = app / 'ui/art'
    shutil.copyfile(ROOT / 'Documentation/pictures/2026-12-24/22-outset-first-scene-village.png', art / 'waker-sea.png')
    for name in ('waker-title.svg', 'waker.svg'):
        shutil.copyfile(ROOT / 'Tools/convert' / name, art / name)
    patch(backend / 'cartridge.py', "    elif port == 'zeldatp':",
          "    elif port == 'windwaker':\n        from waker import convert as wind_waker\n"
          "        region = wind_waker(source, output, report)\n    elif port == 'zeldatp':")
    patch(backend / 'cartridge.py', 'output=str(output), bytes=size)',
          "output=str(output), bytes=size, **({'region': region} if port == 'windwaker' else {}))")
    shutil.copy2(ROOT / 'Build/convert/wwconvert', backend)
    shutil.copy2(ROOT / 'Tools/convert/waker.py', backend)


def build(source, target, asar):
    if target.exists() or target.is_symlink():
        raise FileExistsError(target)
    if not target.parent.is_dir() or target.suffix != '.app':
        raise ValueError('Choose a new .app path in an existing directory.')
    with tempfile.TemporaryDirectory() as work:
        app = Path(work) / 'renderer'
        bundle = Path(work) / target.name
        run('ditto', source, bundle)
        contents = bundle / 'Contents'
        resources = contents / 'Resources'
        archive = resources / 'app.asar'
        info = contents / 'Info.plist'
        plist = plistlib.loads(info.read_bytes())
        if plist['CFBundleShortVersionString'] != '2.1.0':
            raise ValueError('This adapter is for Forge 3DS Converter 2.1.0.')
        run(asar, 'extract', archive, app)
        adapt(app, resources / 'backend')
        for part in ('main.cjs', 'ui/ui.js'):
            run('node', '--check', app / part)
        run(asar, 'pack', app, archive)
        plist.update(CFBundleDisplayName=TITLE, CFBundleName=TITLE,
                     CFBundleIdentifier='org.estebansforge.romconverter.wakerlocal')
        data = archive.read_bytes()
        size, = struct.unpack_from('<I', data, 12)
        header = data[16:16+size]
        assert 'files' in json.loads(header)
        plist['ElectronAsarIntegrity']['Resources/app.asar']['hash'] = hashlib.sha256(header).hexdigest()
        info.write_bytes(plistlib.dumps(plist))
        run('codesign', '--force', '--deep', '--sign', '-', bundle)
        run('codesign', '--verify', '--deep', '--strict', bundle)
        bundle.rename(target)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source', type=Path, default=Path('/Applications/Forge 3DS Converter.app'))
    p.add_argument('--output', type=Path, default=Path.home() / 'Applications' / (TITLE + '.app'))
    p.add_argument('--asar', default='asar')
    args = p.parse_args()
    build(args.source, args.output.absolute(), args.asar)
