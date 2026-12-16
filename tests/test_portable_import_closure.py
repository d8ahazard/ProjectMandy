import ast
from pathlib import Path
import sys
import unittest

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO/'tools'))
import build_portable as builder


MODULES = {path.relative_to(REPO).as_posix() for path in [*(REPO/'tools').glob('*.py'), *(REPO/'python').rglob('*.py')]}


def referenced(path):
    """Repository modules a shipped file can import, including lazy imports inside functions."""
    for node in ast.walk(ast.parse(path.read_text(encoding='utf-8-sig'), str(path))):
        if isinstance(node, ast.Import):
            names = [alias.name for alias in node.names]
        elif isinstance(node, ast.ImportFrom) and node.level == 0 and node.module:
            names = [node.module]+[node.module+'.'+alias.name for alias in node.names]
        else:
            continue
        for name in names:
            parts = name.split('.')
            for candidate in ('tools/'+parts[0]+'.py', 'python/'+'/'.join(parts)+'.py', 'python/'+'/'.join(parts)+'/__init__.py'):
                if (len(parts) == 1 or not candidate.startswith('tools/')) and candidate in MODULES:
                    yield candidate


class PortableImportClosureTests(unittest.TestCase):
    def test_every_shipped_import_of_a_repository_module_is_shipped(self):
        shipped = set(builder.HELPERS+builder.python_package_files(REPO))
        missing = sorted({(source, target) for source in shipped if source.endswith('.py')
                          for target in referenced(REPO/source) if target not in shipped})
        self.assertEqual(missing, [])

    def test_whole_packages_ship(self):
        self.assertIn('python/projectmandy_save/outfits.py', builder.python_package_files(REPO))


if __name__ == '__main__':
    unittest.main()
