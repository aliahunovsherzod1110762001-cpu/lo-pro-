# Сборка MSIX-пакета «Lo Pro Аудиоклавиатура» для Microsoft Store.
# python3 build.py identity.json 1.5.0.0 → /home/claude/store/out/LoPro-Audioklaviatura.msix
import json, os, shutil, subprocess, sys, pathlib, hashlib, zipfile
here = pathlib.Path(__file__).parent
idn = json.load(open(sys.argv[1])); ver = sys.argv[2]
app = pathlib.Path('/home/claude/dik2/app'); out = pathlib.Path('/home/claude/store/out'); out.mkdir(exist_ok=True)
root = pathlib.Path('/home/claude/store/pkgroot')
shutil.rmtree(root, ignore_errors=True); root.mkdir()
shutil.copytree(app, root / 'App', ignore=shutil.ignore_patterns('*.txt', '*.wav', '*.log'))
shutil.copy('/home/claude/dik2/licenses-tinyasr.txt', root / 'App' / 'THIRD-PARTY-NOTICES-TinyASR.txt')   # лицензии TinyASR и Silero VAD
subprocess.run([sys.executable, str(here / 'assets.py'), str(root)], check=True)
x = lambda s: s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;').replace('"', '&quot;')
NAME = 'Lo Pro Аудиоклавиатура'
DESC = 'Голосовой ввод: говоришь — текст печатается в любой программе'
manifest = f'''<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10"
         xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10"
         xmlns:desktop="http://schemas.microsoft.com/appx/manifest/desktop/windows10"
         xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities"
         IgnorableNamespaces="uap desktop rescap">
  <Identity Name="{x(idn['Name'])}" Publisher="{x(idn['Publisher'])}" Version="{ver}" ProcessorArchitecture="x64"/>
  <Properties>
    <DisplayName>{NAME}</DisplayName>
    <PublisherDisplayName>{x(idn['PublisherDisplayName'])}</PublisherDisplayName>
    <Logo>Assets\\StoreLogo.png</Logo>
    <Description>{DESC}</Description>
  </Properties>
  <Dependencies>
    <TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.17763.0" MaxVersionTested="10.0.26100.0"/>
  </Dependencies>
  <Resources>
    <Resource Language="ru-RU"/>
    <Resource Language="en-US"/>
  </Resources>
  <Applications>
    <Application Id="AudioKeyboard" Executable="App\\Diktovka.exe" EntryPoint="Windows.FullTrustApplication">
      <uap:VisualElements DisplayName="{NAME}" Description="{DESC}" BackgroundColor="transparent"
                          Square150x150Logo="Assets\\Square150x150Logo.png" Square44x44Logo="Assets\\Square44x44Logo.png">
        <uap:DefaultTile Wide310x150Logo="Assets\\Wide310x150Logo.png" ShortName="Аудиоклавиатура"/>
      </uap:VisualElements>
      <Extensions>
        <desktop:Extension Category="windows.startupTask" Executable="App\\Diktovka.exe" EntryPoint="Windows.FullTrustApplication">
          <desktop:StartupTask TaskId="LoProAutostart" Enabled="false" DisplayName="{NAME}"/>
        </desktop:Extension>
      </Extensions>
    </Application>
  </Applications>
  <Capabilities>
    <Capability Name="internetClient"/>
    <rescap:Capability Name="runFullTrust"/>
    <DeviceCapability Name="microphone"/>
  </Capabilities>
</Package>
'''
(root / 'AppxManifest.xml').write_text(manifest, 'utf-8')
# Указатель картинок (resources.pri) — makepri.exe из Windows SDK под Wine, по папке с одними Assets.
wcs = pathlib.Path('/home/claude/store/wcs/windows-10/x64')
pics = here / 'pics'; shutil.rmtree(pics, ignore_errors=True); shutil.copytree(root / 'Assets', pics / 'Assets')
env = dict(os.environ, WINEPREFIX='/tmp/wh2/.wine', WINEDEBUG='-all', XDG_RUNTIME_DIR='/run/user/0', DISPLAY=':9')
z = lambda p: 'Z:' + str(p).replace('/', '\\')
r = subprocess.run(['wine', str(wcs / 'makepri.exe'), 'new', '/pr', z(pics), '/cf', z(here / 'priconfig.xml'), '/in', idn['Name'],
                    '/of', z(root / 'resources.pri'), '/o'], capture_output=True, env=env)
if not (root / 'resources.pri').exists(): sys.exit('makepri: ' + r.stdout.decode('utf-16-le', 'ignore')[-1500:])
target = out / 'LoPro-Audioklaviatura.msix'; target.unlink(missing_ok=True)
mk = '/home/claude/store/msix-packaging/.vs/bin/makemsix'
r = subprocess.run([mk, 'pack', '-d', str(root), '-p', str(target)], capture_output=True, text=True)
if r.returncode: sys.exit(f'makemsix pack: {r.returncode}\n{r.stdout[-1500:]}{r.stderr[-1500:]}')
# Проверка: распаковать тем же кодом Microsoft (без проверки подписи) и сверить каждый файл.
chk = pathlib.Path('/tmp/msixchk'); shutil.rmtree(chk, ignore_errors=True)
r = subprocess.run([mk, 'unpack', '-p', str(target), '-d', str(chk), '-ss'], capture_output=True, text=True)
if r.returncode: sys.exit(f'makemsix unpack: {r.returncode}\n{r.stdout[-1500:]}{r.stderr[-1500:]}')
h = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
src = {p.relative_to(root): h(p) for p in root.rglob('*') if p.is_file()}
got = {p.relative_to(chk): h(p) for p in chk.rglob('*') if p.is_file() and p.name not in ('AppxBlockMap.xml', '[Content_Types].xml', 'AppxSignature.p7x')}
bad = [str(k) for k in src if got.get(k) != src[k]]
if bad: sys.exit('не совпали: ' + ', '.join(bad[:10]))
print(target, target.stat().st_size, 'файлов', len(src), 'проверено')
