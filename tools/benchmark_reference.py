"""Freeze an explicitly selected benchmark reference; never teleport at launch."""
import hashlib
import json
from pathlib import Path
import re


def prepare(profile, shvi):
    selected = profile.get('benchmark_reference')
    if selected is None:
        return {'enabled': False}
    expected = profile.get('benchmark_reference_sha256', '')
    if not isinstance(expected, str) or not re.fullmatch('[0-9a-f]{64}', expected):
        raise ValueError('Benchmark reference requires its reviewed SHA256')
    source = Path(selected)
    with source.open('rb') as stream:
        data = stream.read(16385)
    if len(data) > 16384 or hashlib.sha256(data).hexdigest() != expected:
        raise ValueError('Benchmark reference changed or exceeds 16 KiB')
    value = json.loads(data)
    if not isinstance(value, dict) or value.get('schema') != 'ProjectMandy.BenchmarkReference' or value.get('version') != 1:
        raise ValueError('Unsupported benchmark reference schema')
    # The addon independently validates title identity, exact fields, model,
    # numeric bounds and finite values before accepting this reference.
    destination = Path(shvi) / 'benchmark_scene.json'
    with destination.open('xb') as stream:
        stream.write(data)
    return {'enabled': True, 'source': str(source.resolve()), 'sha256': expected,
            'frozen': str(destination.resolve()), 'automatic_teleport': False}
