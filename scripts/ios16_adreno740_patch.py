"""Stage the native Adreno740 (ABI v2) driver as one optional kernel module.

The driver lives in ios16/gpu/adreno740/ and is upstream UniXNU's Adreno740
(a740/a750 GMU, SMMU, rings, VM and the IOAcceleratorES user client), plus the
giulia board hook that builds this kernel's device nodes by hand.

Every translation unit is registered against one AMFI anchor and consolidated
with the other optional drivers by ios16_module_registry, so the profile keeps
a single registration patch.
"""
from pathlib import Path
import difflib
import re
from ios16_sources import kernel_source

PATCH = '0092-giulia-adreno740.patch'
FILES = 'iokit/conf/files.arm64'
TABLE = 'iokit/KernelConfigTables.cpp'
# The accelerator redeclares the original IOAcceleratorES base for Metal plugin
# discovery and checks the iOS17 IOService extent; it is staged only once that
# ABI is settled. The two *Test.cpp units need their host harness.
SKIP = {'NativeAdrenoAccelerator.cpp', 'NativeGpuPerfCountersTest.cpp',
        'NativeGpuTraceTest.cpp'}
# Generated from the operator's local firmware; this kernel build has no
# vendor bytes, so the driver's optional GMU rule/command-database paths stay
# compiled out (they are already written as __has_include guards).
GENERATED = ('ShengGmuSource.h', 'ShengGmuVotesSource.h', 'ShengGmuCommandDbSource.h')


def source_dir(root):
    return Path(root) / 'ios16/gpu/adreno740'


def stage_text(text):
    for name in GENERATED:
        text = re.sub(
            r'#if __has_include\("' + re.escape(name) + r'"\)\n'
            r'#include "' + re.escape(name) + r'"\n'
            r'#define [^\n]*\n#endif\n',
            '/* ' + name + ' is generated from local firmware; not part of this build. */\n',
            text)
    # XNU's kernel build has no C99 <stdint.h>/<stddef.h>. The driver's units
    # and headers include them for the fixed-width types, so point those at the
    # kernel's own <sys/types.h> instead of dropping the include (which leaves
    # C units such as AdrenoPM4.c without uint32_t).
    text = text.replace('#include <stdint.h>\n', '#include <sys/types.h>\n')
    text = text.replace('#include <stddef.h>\n', '')
    return kernel_source(text)


def unit_line(name):
    return 'iokit/Kernel/arm/' + name.ljust(65) + ' optional iokitcpp\n'


def adreno740_patch(out, root):
    base = source_dir(root)
    if not base.is_dir():
        raise ValueError('Adreno740 source tree is missing: ' + str(base))
    entries = [p for p in sorted(base.iterdir())
               if p.suffix in ('.c', '.cpp', '.h', '.inc') and p.name not in SKIP]
    cpp = [p.name for p in entries if p.suffix == '.cpp']
    c = [p.name for p in entries if p.suffix == '.c']
    if len(cpp) != 31 or len(c) != 10:
        raise ValueError('Adreno740 unit inventory changed: %u cpp, %u c' % (len(cpp), len(c)))
    lines = [unit_line(name) for name in cpp + c]
    patch = ('--- a/' + FILES + '\n+++ b/' + FILES + '\n'
             f'@@ -14,2 +14,{2 + len(lines)} @@\n'
             ' iokit/Kernel/arm/SweetKeyStore.cpp                               optional iokitcpp\n'
             + ''.join('+' + line for line in lines) +
             ' iokit/Kernel/arm/GiuliaAMFI.cpp                                  optional iokitcpp\n'
             '--- a/' + TABLE + '\n+++ b/' + TABLE + '\n'
             '@@ -55,3 +55,9 @@\n'
             '     "     \'IOMatchCategory\' = AppleMobileFileIntegrity;"\n'
             '     "   },"\n'
             '+    "   {"\n'
             '+    "     \'IOClass\'         = AdrenoGiulia;"\n'
             '+    "     \'IOProviderClass\' = IOResources;"\n'
             '+    "     \'IOResourceMatch\' = IOBSD;"\n'
             '+    "     \'IOMatchCategory\' = AdrenoGiulia;"\n'
             '+    "   },"\n'
             '     "   {"\n')
    for path in entries:
        data = stage_text(path.read_text(encoding='utf-8', errors='surrogateescape'))
        patch += ''.join(difflib.unified_diff(
            [], data.splitlines(True), fromfile='/dev/null',
            tofile='b/iokit/Kernel/arm/' + path.name))
    (Path(out) / PATCH).write_text(patch, encoding='utf-8', newline='\n')
    return {'translation_units': [name for name in cpp + c], 'personalities': ['AdrenoGiulia'],
            'registration_patch': PATCH}
