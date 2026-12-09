"""Private output boundary for source checkouts and relocated portable helpers."""
from __future__ import annotations

from pathlib import Path


def private_output_path(path, source_root):
    """Keep generated catalogs/snapshots outside source and the whole app."""
    result = Path(path).resolve()
    source = Path(source_root).resolve()
    boundary=source.parent if source.name.lower()=='data' else source
    if result==boundary or boundary in result.parents:
        raise ValueError('Private output must remain outside source and the whole immutable application package')
    return result
