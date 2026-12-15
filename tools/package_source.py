"""Package a reviewed Git-tracked source preview, without runtime dependencies."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
import zipfile
import importlib.util

ROOT_FILES = {'README.md', 'README.txt', 'CONTRIBUTING.md', 'LICENSE', 'NOTICE.txt',
              'AGENTS.md', '.gitignore', '.gitattributes', 'Start-ProjectMandy.cmd',
              'Start-Mandy-Experiment.cmd', 'licenses/scripthook-vi/LICENSE'}
DOC_JSON = {'docs/mod-set-coverage.json', 'docs/phase1-coverage.json'}
ORIGINAL_ART = {'assets/project-mandy-mark.svg'}
CATALOG_READER_SOURCES = frozenset('tools/catalog_reader/'+name for name in (
    'Cargo.toml','Cargo.lock','LICENSE.forge9','LICENSE.sixng','NOTICE.md',
    'src/main.rs','src/meta7a.rs','src/pso.rs','src/resource.rs',
    'src/rpf9/crypto.rs','src/rpf9/entry.rs','src/rpf9/header.rs','src/rpf9/reader.rs'))
COMMUNITY_DOCS = {'marketing/STRATEGY.md', 'marketing/COMMUNITY_IDEAS.md'}
# Installer authoring only; the payload fragment is generated outside source.
MSI_SOURCES = frozenset({'distribution/msi/ProjectMandy.wxs'})
SOURCE_SUFFIXES = {'.py', '.cpp', '.hpp', '.h'}
FORBIDDEN_PARTS = {'.git', 'private', 'vendor', 'deps', 'build', 'dist', 'runs',
                   'profiles', 'natives', 'screenshots', 'captures', '__pycache__'}
PRIVATE_NOTES = {'post_queue', 'targets', 'metrics'}
RUNTIME_NAMES = {'log', 'logs', 'startup', 'console', 'ui_status', 'ui_reply',
                 'state', 'profile', 'receipt', 'capture', 'screenshot'}
SECRET_PATTERNS = (
    re.compile(r'-----BEGIN (?:[A-Z]+ )?PRIVATE KEY-----'),
    re.compile(r'\bgh[pousr]_[A-Za-z0-9]{20,}\b'),
    re.compile(r'\bgithub_pat_[A-Za-z0-9_]{30,}\b'),
    re.compile(r'\bAKIA[A-Z0-9]{16}\b'),
    re.compile(r'\bsk-[A-Za-z0-9_-]{32,}\b'),
    re.compile(r'(?i)\b(?:authorization\s*:\s*bearer)\s+[A-Za-z0-9._-]{24,}'),
)
MAX_FILE = 768 * 1024
BUNDLED_MAPPING_FILES=frozenset('data/catalogs/'+name+'.json'for name in('vehicles','models','clothing'))
BUNDLED_MAPPING_LIMIT=4 << 20
MAX_TOTAL = 16 * 1024 * 1024
REVIEW_MANIFEST = 'distribution/source-files.txt'
MANDATORY = {'README.md', 'LICENSE', 'NOTICE.txt', 'tools/package_source.py', REVIEW_MANIFEST}


class PackageError(ValueError):
    pass


def sha256(raw):
    return hashlib.sha256(raw).hexdigest()


def boundary_allowed(name):
    """Non-overridable source boundary, independent of review-list membership."""
    path = PurePosixPath(name)
    if (not name or '\\' in name or path.is_absolute() or
            any(part in ('', '.', '..') for part in name.split('/')) or
            any(ord(c) < 32 or c == ':' for c in name)):
        return False
    if any(part.lower() in FORBIDDEN_PARTS for part in path.parts):
        return False
    if ('.private.' in name.lower() or path.stem.lower() in PRIVATE_NOTES or
            (path.stem.lower() in RUNTIME_NAMES and path.suffix not in SOURCE_SUFFIXES | {'.patch'})):
        return False
    if name == REVIEW_MANIFEST:
        return True
    if name in BUNDLED_MAPPING_FILES:return True
    if name in ROOT_FILES or name in DOC_JSON or name in ORIGINAL_ART or name in COMMUNITY_DOCS or name in CATALOG_READER_SOURCES or name in MSI_SOURCES:
        return True
    if path.parts[0] in {'src', 'tests', 'python', 'tools'}:
        return path.suffix in SOURCE_SUFFIXES or path.name in {'README.txt', 'README.md', 'CMakeLists.txt'}
    if name.startswith('marketing/scripts/'):
        return path.suffix == '.py' or name == 'marketing/scripts/README.md'
    if path.parts[0] == 'adapters':
        return path.suffix in {'.hpp', '.h', '.cpp', '.patch', '.txt', '.md'}
    if path.parts[0] == 'docs':
        return path.suffix in {'.md', '.txt'}
    if name.startswith('.github/ISSUE_TEMPLATE/'):
        return path.suffix in {'.yml', '.yaml', '.md'}
    if name.startswith('.github/discussions/'):
        return path.suffix == '.md'
    return False


def validate_bundled_mapping(source_root,name,raw):
    """Only three reviewed factual metadata schemas cross the data boundary."""
    if name not in BUNDLED_MAPPING_FILES:raise PackageError('Unreviewed bundled mapping filename')
    if not 0<len(raw)<=BUNDLED_MAPPING_LIMIT:raise PackageError('Bundled mapping exceeds4MiB')
    try:
        document=json.loads(raw.decode('utf-8'))
        validator=Path(__file__).resolve().parents[1]/'python/projectmandy_catalog/bundled.py'
        spec=importlib.util.spec_from_file_location('_mandy_mapping_package_validator',validator)
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        module.load(Path(name).stem,title_sha256=document.get('title_sha256'),locale=document.get('locale'),
            root=Path(source_root)/'data/catalogs')
        if (Path(source_root)/name).read_bytes()!=raw:raise ValueError('Bundled mapping changed during validation')
    except (OSError,ValueError,TypeError,AttributeError,RecursionError)as error:
        raise PackageError('Bundled mapping failed its metadata-only schema: '+name)from error


def reviewed_sources(source_root):
    """Read exact reviewed names. Extensions never grant export permission."""
    root = Path(source_root).resolve(strict=True)
    path = root / REVIEW_MANIFEST
    if path.is_symlink() or not path.is_file() or path.stat().st_size > 256 * 1024:
        raise PackageError('A bounded regular reviewed source manifest is required')
    names = [line.strip() for line in path.read_text(encoding='utf-8-sig').splitlines()
             if line.strip() and not line.lstrip().startswith('#')]
    if (not 1 <= len(names) <= 4096 or len({name.casefold() for name in names}) != len(names)):
        raise PackageError('Reviewed source manifest is empty, oversized or duplicated')
    if not MANDATORY <= set(names):
        raise PackageError('Reviewed source manifest omits mandatory notices, packaging tool or itself')
    for name in names:
        if not boundary_allowed(name):
            raise PackageError('Reviewed manifest cannot override source exclusions: ' + name)
    return frozenset(names)


def allowed_source(name, reviewed=None):
    """Both explicit path review and the hard source boundary must approve."""
    if not boundary_allowed(name):
        return False
    if reviewed is None:
        reviewed = reviewed_sources(Path(__file__).resolve().parents[1])
    return name in reviewed


def validated_payloads(source_root, names):
    source_root = Path(source_root).resolve(strict=True)
    if not source_root.is_dir():
        raise PackageError('Source root must be a directory')
    if (not 1 <= len(names) <= 4096 or not all(isinstance(n, str) for n in names) or
            len({n.casefold() for n in names}) != len(names)):
        raise PackageError('Source manifest is empty, too large or has duplicate paths')
    reviewed = reviewed_sources(source_root)
    supplied = set(names)
    extra = supplied - reviewed
    if extra:
        raise PackageError('Source payload has not been reviewed: ' + sorted(extra)[0])
    missing = reviewed - supplied
    if missing:
        raise PackageError('Incomplete reviewed source export; partial exports are unsupported: ' + sorted(missing)[0])
    payloads = []
    total = 0
    for name in sorted(names):
        if not allowed_source(name, reviewed):
            raise PackageError('Unapproved source payload: ' + name)
        path = source_root.joinpath(*PurePosixPath(name).parts)
        try:
            resolved = path.resolve(strict=True)
        except FileNotFoundError as error:
            raise PackageError('Reviewed source file is missing: ' + name) from error
        if path.is_symlink() or not resolved.is_relative_to(source_root) or not resolved.is_file():
            raise PackageError('Source payload must be a regular file inside source root: ' + name)
        maximum=BUNDLED_MAPPING_LIMIT if name in BUNDLED_MAPPING_FILES else MAX_FILE
        if resolved.stat().st_size > maximum:
            raise PackageError('Source payload exceeds size limit: ' + name)
        raw = resolved.read_bytes()
        total += len(raw)
        if len(raw) > maximum or total > MAX_TOTAL or b'\x00' in raw:
            raise PackageError('Source payload is binary or exceeds size limits: ' + name)
        try:
            text = raw.decode('utf-8-sig')
        except UnicodeDecodeError as error:
            raise PackageError('Source payload must be UTF-8 text: ' + name) from error
        if any(pattern.search(text) for pattern in SECRET_PATTERNS):
            # Never echo the matched value into a log.
            raise PackageError('Potential secret in source payload: ' + name)
        if name in BUNDLED_MAPPING_FILES:validate_bundled_mapping(source_root,name,raw)
        if name in ORIGINAL_ART and re.search(r'<(?:image|script|foreignObject)\b|(?:href|src)\s*=', text, re.I):
            raise PackageError('Original SVG must not embed external or raster content: ' + name)
        payloads.append((name, raw))
    return payloads


def create_package(source_root, output_dir, names, *, name='ProjectMandy-0.1.0-source-preview',
                   source_commit=None, verify_unchanged=None):
    source_root = Path(source_root).resolve(strict=True)
    output_dir = Path(output_dir).resolve()
    if output_dir == source_root or output_dir.is_relative_to(source_root):
        raise PackageError('Output directory must stay outside source root')
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._-]{0,95}', name) or name.lower().endswith('.zip'):
        raise PackageError('Package name must be a simple name without a .zip extension')
    if source_commit is not None and not re.fullmatch(r'[0-9a-f]{40,64}', source_commit):
        raise PackageError('Source commit must be a full hexadecimal object ID')
    payloads = validated_payloads(source_root, list(names))
    if verify_unchanged:
        verify_unchanged()
    manifest = {
        'schema': 1, 'kind': 'ProjectMandy-source-preview', 'name': name,
        'archive_timestamp': '1980-01-01T00:00:00Z',
        'source_commit': source_commit, 'phase1_release_ready': False,
        'payload_policy': 'Explicit reviewed tracked source manifest; no runtime payloads or dependencies',
        'reviewed_manifest': REVIEW_MANIFEST,
        'reviewed_manifest_sha256': sha256(dict(payloads)[REVIEW_MANIFEST]),
        'files': [{'path': path, 'bytes': len(raw), 'sha256': sha256(raw)} for path, raw in payloads],
        'review_scope': 'Path/type/size/text/secret checks supplement author and license review; no runtime test implied',
    }
    encoded_manifest = (json.dumps(manifest, indent=2, ensure_ascii=False) + '\n').encode('utf-8')
    output_dir.mkdir(parents=True, exist_ok=True)
    archive = output_dir / (name + '.zip')
    created = False
    try:
        with archive.open('xb') as stream:
            created = True
            with zipfile.ZipFile(stream, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as zipped:
                def write(path, raw):
                    info = zipfile.ZipInfo(name + '/' + path, date_time=(1980, 1, 1, 0, 0, 0))
                    info.create_system = 3
                    info.external_attr = 0o100644 << 16
                    info.compress_type = zipfile.ZIP_DEFLATED
                    zipped.writestr(info, raw, compresslevel=6)
                for path, raw in payloads:
                    write(path, raw)
                write('source-manifest.json', encoded_manifest)
        with zipfile.ZipFile(archive) as zipped:
            if zipped.testzip() is not None:
                raise PackageError('Source archive integrity check failed')
        return {'archive': str(archive), 'bytes': archive.stat().st_size,
                'sha256': sha256(archive.read_bytes()), 'files': len(payloads),
                'source_commit': source_commit, 'manifest': manifest}
    except BaseException:
        if created:
            archive.unlink(missing_ok=True)
        raise


def git_snapshot(source_root):
    root = Path(source_root).resolve(strict=True)
    def git(*args):
        return subprocess.check_output(['git', '-C', str(root), *args], stderr=subprocess.PIPE)
    actual_root = Path(git('rev-parse', '--show-toplevel').decode('utf-8').strip()).resolve()
    if actual_root != root:
        raise PackageError('--source-root must identify the Git checkout root')
    if git('status', '--porcelain', '--untracked-files=no').strip():
        raise PackageError('Commit the reviewed tracked source snapshot before packaging')
    commit = git('rev-parse', 'HEAD').decode('ascii').strip()
    names = [n.decode('utf-8') for n in git('ls-files', '-z').split(b'\x00') if n]
    return commit, names


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source-root', type=Path, required=True)
    parser.add_argument('--output-dir', '--out', type=Path, required=True)
    parser.add_argument('--name', default='ProjectMandy-0.1.0-source-preview')
    parser.add_argument('--manifest', type=Path, help='Optional JSON assertion of the exact checked-in reviewed list; cannot add files or make a partial export')
    args = parser.parse_args()
    try:
        commit, tracked = git_snapshot(args.source_root)
        names = sorted(reviewed_sources(args.source_root))
        if not set(names) <= set(tracked):
            raise PackageError('Every reviewed source file must be Git-tracked before export')
        if args.manifest:
            names = json.loads(args.manifest.read_text(encoding='utf-8-sig'))
            if (not isinstance(names, list) or not all(isinstance(n, str) for n in names)
                    or not set(names) <= set(tracked)):
                raise PackageError('Explicit manifest must be a JSON list of tracked source paths')
        def unchanged():
            if git_snapshot(args.source_root) != (commit, tracked):
                raise PackageError('Tracked source snapshot changed during packaging')
        result = create_package(args.source_root, args.output_dir, names, name=args.name,
                                source_commit=commit, verify_unchanged=unchanged)
        print(json.dumps({key: value for key, value in result.items() if key != 'manifest'}, indent=2))
    except (PackageError, OSError, subprocess.CalledProcessError, json.JSONDecodeError) as error:
        parser.exit(1, str(error) + '\n')


if __name__ == '__main__':
    main()
