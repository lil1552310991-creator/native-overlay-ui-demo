"""Build the temporary MT bundle and verify its payload against build outputs."""
import base64
import gzip
import hashlib
import io
import sys
import tarfile
from pathlib import Path

source, out = map(Path, sys.argv[1:])
names = ['root-host.jar', 'libpersona_root.so', 'libpersona_song.so']
names += ['assets/' + n for n in (
    'anton.ttf bangers.ttf cover-aliases.txt music-cjk-LICENSE.txt music-cjk.ttf '
    'panel-shadow.png rail-black.ttf rail-cjk-fallback.ttf row-type.png row-type.tsv tracks.tsv').split()]
names += [f'assets/{name}-{i}.{ext}' for i in range(1, 6)
          for name, ext in [('cover','jpg'),('song','mp3'),('song','tsv')]]
buf = io.BytesIO()
with gzip.GzipFile(fileobj=buf, mode='wb', mtime=0) as gz, tarfile.open(fileobj=gz, mode='w|', format=tarfile.USTAR_FORMAT) as tar:
    for name in names:
        data = (source/name).read_bytes()
        info = tarfile.TarInfo(name)
        info.size, info.mode = len(data), 0o600
        tar.addfile(info, io.BytesIO(data))
blob = buf.getvalue()
digest = hashlib.sha256(blob).hexdigest()
payload = base64.encodebytes(blob)
header = Path(__file__).with_name('launch.sh').read_text(encoding='utf-8').rstrip()
header = header.replace('@TAG@', digest[:12]).replace('@HASH@', digest).replace('@BYTES@', str(len(payload)))
out.parent.mkdir(parents=True, exist_ok=True)
out.write_bytes(header.encode() + b'\n' + payload)
data = out.read_bytes()
decoded = base64.b64decode(b''.join(data[-len(payload):].splitlines()), validate=True)
assert hashlib.sha256(decoded).hexdigest() == digest
with tarfile.open(fileobj=io.BytesIO(decoded), mode='r:gz') as tar:
    assert tar.getnames() == names
    for name in names:
        assert tar.getmember(name).isfile() and tar.extractfile(name).read() == (source/name).read_bytes()
print(f'{len(names)} files verified; {len(data)} bytes; SHA256 {hashlib.sha256(data).hexdigest()}')
