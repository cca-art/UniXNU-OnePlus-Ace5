#!/usr/bin/env python3
"""Route darwin-xnu-build's compiler through ccache without spaces in CC.

xcodebuild treats CC as a single path; "ccache /path/clang" is escaped and
fails to spawn. Write a tiny wrapper per compiler and point CC/CXX at it.

usage: wire-ccache.py <build.sh> [ccache] [clang] [clang++]
"""
import pathlib
import shutil
import sys

build = pathlib.Path(sys.argv[1]).resolve()
ccache = sys.argv[2] if len(sys.argv) > 2 else (shutil.which('ccache') or '/usr/local/bin/ccache')
clang = sys.argv[3] if len(sys.argv) > 3 else shutil.which('clang')
clangxx = sys.argv[4] if len(sys.argv) > 4 else shutil.which('clang++')
if not clang or not clangxx:
    raise SystemExit('clang not found')

for tool, compiler in (('CC', clang), ('CXX', clangxx)):
    wrapper = build.parent / ('ccache-' + tool.lower())
    wrapper.write_text('#!/bin/sh\nexec "%s" "%s" "$@"\n' % (ccache, compiler))
    wrapper.chmod(0o755)
    old = 'export %s="$(xcrun -find %s)"' % (tool, 'clang' if tool == 'CC' else 'clang++')
    text = build.read_text()
    if old not in text:
        raise SystemExit('anchor missing: ' + old)
    build.write_text(text.replace(old, 'export %s="%s"' % (tool, wrapper)))
    print('wired', tool, '->', wrapper)
