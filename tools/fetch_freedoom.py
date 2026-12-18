#!/usr/bin/env python3
"""fetch_freedoom.py <folder>: download Freedoom 0.13.0 (BSD-3) from its GitHub release, check it against the pinned
hash, and take out freedoom1.wad and the licence files. Does nothing when the WAD is already there and right."""
import hashlib, io, pathlib, sys, urllib.request, zipfile
URL = 'https://github.com/freedoom/freedoom/releases/download/v0.13.0/freedoom-0.13.0.zip'
ZIP_SHA256 = '3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59'   # as in the release's signed CHECKSUM file
WAD_SHA256 = '7323bcc168c5a45ff10749b339960e98314740a734c30d4b9f3337001f9e703d'
out = pathlib.Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
wad = out / 'freedoom1.wad'
sha = lambda b: hashlib.sha256(b).hexdigest()
if wad.exists() and sha(wad.read_bytes()) == WAD_SHA256: sys.exit(0)
print('downloading', URL)
data = urllib.request.urlopen(URL, timeout=60).read()
got = sha(data)
if got != ZIP_SHA256: sys.exit('the download is not the pinned Freedoom 0.13.0: ' + got)
z = zipfile.ZipFile(io.BytesIO(data))
names = {n.rsplit('/', 1)[-1]: n for n in z.namelist()}
w = z.read(names['freedoom1.wad'])
if sha(w) != WAD_SHA256: sys.exit('freedoom1.wad is not the pinned one: ' + sha(w))
wad.write_bytes(w)
for n in ('COPYING.txt', 'CREDITS.txt', 'CREDITS-MUSIC.txt'): (out / n).write_bytes(z.read(names[n]))
