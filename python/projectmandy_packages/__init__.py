"""ProjectMandy's original declarative package format and local manager.

Installing a package never executes it. Native libraries, Python/Lua source and
game assets are outside this first recipe-only format.
"""
from .archive import build_package, inspect_package
from .manifest import PackageError, SDK_VERSION, validate_manifest, manifest_schema
from .store import PackageStore

__all__ = ['PackageError', 'SDK_VERSION', 'validate_manifest', 'manifest_schema',
           'build_package', 'inspect_package', 'PackageStore']
