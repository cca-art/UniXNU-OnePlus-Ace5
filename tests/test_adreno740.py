"""The native Adreno740 driver stages as one optional, firmware-free module."""
import tempfile
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
sys.path.insert(0, str(ROOT / 'scripts'))
from driver_module_fixture import apply_modules, write
from ios16_adreno740_patch import adreno740_patch, SKIP, PATCH, source_dir


class Adreno740(unittest.TestCase):
    def test_source_inventory(self):
        names = [p.name for p in source_dir(ROOT).iterdir() if p.suffix in ('.c', '.cpp')]
        self.assertEqual(len([n for n in names if n.endswith('.cpp') and n not in SKIP]), 31)
        self.assertEqual(len([n for n in names if n.endswith('.c')]), 10)
        for required in ('AdrenoGiulia.cpp', 'NativeAdrenoService.cpp', 'AdrenoStubs.c',
                         'ArmSmmu4KProgram.c', 'AdrenoPM4.h', 'AdrenoPM4.c'):
            self.assertTrue((source_dir(ROOT) / required).is_file(), required)

    def test_patch_registers_units_and_personality(self):
        with tempfile.TemporaryDirectory() as temp:
            out = Path(temp)
            report = adreno740_patch(out, ROOT)
            patch = (out / PATCH).read_text()
        self.assertEqual(len(report['translation_units']), 41)
        self.assertEqual(report['personalities'], ['AdrenoGiulia'])
        self.assertIn("'IOClass'         = AdrenoGiulia;", patch)
        self.assertIn("'IOMatchCategory' = AdrenoGiulia;", patch)
        self.assertIn('NativeAdrenoService.cpp', patch)
        # Firmware-derived headers are optional; the staging drops the guards
        # instead of shipping vendor bytes or a broken include.
        for generated in ('ShengGmuSource.h', 'ShengGmuVotesSource.h', 'ShengGmuCommandDbSource.h'):
            self.assertNotIn('#include "' + generated + '"', patch)

    def test_composed_profile_has_the_driver(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            registry = apply_modules(folder, ['gpu', 'gpu_native'])
            units = (folder / 'iokit/conf/files.arm64').read_text()
            config = (folder / 'iokit/KernelConfigTables.cpp').read_text()
            self.assertIn('AdrenoGiulia.cpp', units)
            self.assertIn('AdrenoGiulia', config)
            for unit in registry['translation_units']:
                self.assertTrue((folder / unit).is_file(), unit)
        self.assertEqual(registry['modules'][-1], 'gpu_native')


if __name__ == '__main__':
    unittest.main()
