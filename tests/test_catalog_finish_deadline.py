from pathlib import Path
import re
import unittest


class ColdCatalogDeadline(unittest.TestCase):
    def test_loader_and_runtime_agree_during_first_install(self):
        root = Path(__file__).resolve().parents[1]
        loader = (root / 'tools/pm_larp_backend.py').read_text(encoding='utf-8')
        native = (root / 'runtime/engines/larp/crates/larp-gpu/src/pipeline/metadata_prepare.rs').read_text(encoding='utf-8')
        seconds = int(re.search(r'CATALOG_PREPARATION_SECONDS = (\d+)', loader)[1])
        self.assertEqual(1200, seconds)
        self.assertIn(f'CONTINUING_REGISTRATION_LIMIT: Duration = Duration::from_secs({seconds})', native)
        self.assertIn("owned['continue_deadline']=time.monotonic()+CATALOG_PREPARATION_SECONDS", loader)
        self.assertRegex(native, r'wait_for_continue\(&config.dir,\s*&config.nonce,\s*std::process::id\(\),\s*CONTINUING_REGISTRATION_LIMIT\)')
        self.assertIn('release_limit(catalog_only)', native)
