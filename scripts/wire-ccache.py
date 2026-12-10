#!/usr/bin/env python3
"""Route darwin-xnu-build's compiler through ccache.

build.sh resolves CC/CXX with `xcrun -find`; wrapping those two exports keeps
every other flag and the Xcode toolchain selection untouched. ccache hashes the
preprocessed source, so a rebuild only compiles the driver files that changed.
"""
import pathlib
import sys

path = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else 'dxb/build.sh')
text = path.read_text()
if 'ccache' in text:
    print('ccache already wired')
    sys.exit(0)
for tool, flag in (('CC', 'clang'), ('CXX', 'clang++')):
    old = 'export %s="$(xcrun -find %s)"' % (tool, flag)
    if old not in text:
        raise SystemExit('anchor missing: ' + old)
    text = text.replace(old, 'export %s="ccache $(xcrun -find %s)"' % (tool, flag))
path.write_text(text)
print('ccache wired into', path)
