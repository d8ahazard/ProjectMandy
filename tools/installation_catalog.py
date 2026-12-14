"""Prepare installation-derived display metadata before a playable launch.

The reader is a separately built, explicitly hashed local tool. Its output is
data, never executable configuration or reusable process authority. No recovered
catalog, key material or localization text belongs in this module/package.
"""
from __future__ import annotations
import hashlib
import json
import os
from pathlib import Path
import subprocess
import shutil
import sys
import time
import uuid
from contextlib import contextmanager

from pm_runtime import PRIVATE, REPO, private_path, read_json, sha256, write_json
from wardrobe_owned_broker import context_lock

SCHEMA = 'ProjectMandy.InstallationCatalog'
VERSION = 1
MAPPER_VERSION = 1
DOMAINS = ('wardrobe', 'weapons', 'vehicles')
MAX_REPORT = 128 << 20
ARCHIVE_PREPARATION_FIELDS=('schema','version','title_sha256','locale','generation','status','scan_policy',
    'archive_directory_headers_complete','archive_directories_complete','archive_inventory_complete',
    'nested_inventory_complete','runtime_handoff_ready','deferred_archives')


class CatalogPreparationError(ValueError):
    """A known prelaunch failure with a durable, actionable private report."""
    def __init__(self, message, report=None):
        self.report = str(report) if report else None
        super().__init__(message + (f' Details: {report}' if report else ''))


def _digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(',', ':')).encode()).hexdigest()


def runtime_handoff_ready(value,mode,archives):
    """Deferred payload inspection is explicit and allowed only in prepared mode."""
    if mode!='prepared' or not isinstance(value,dict):return False
    if value.get('status')!='runtime_required' or value.get('scan_policy')!='metadata-first':return False
    if value.get('archive_directories_complete')is not True and value.get('archive_directory_headers_complete')is not True:return False
    if value.get('runtime_handoff_ready')is not True:return False
    if value.get('archive_inventory_complete')is not False or value.get('nested_inventory_complete')is not False:return False
    rows=value.get('deferred_archives')
    if not isinstance(rows,list)or not rows or len(rows)>len(archives):return False
    available={row['path'] for row in archives};seen=set()
    for row in rows:
        if not isinstance(row,dict):return False
        name=row.get('archive');count=row.get('entries')
        if not isinstance(name,str)or name not in available or name in seen:return False
        if type(count)is not int or not 0<=count<=1_000_000 or not isinstance(row.get('reason'),str)or not row['reason']:return False
        if value.get('archive_directories_complete')is not True:
            if row.get('count_basis')!='declared-header' or row.get('table_decoded')is not False:return False
        seen.add(name)
    return True


def mapping_identity():
    """Invalidate semantics automatically, without keying on renderer/UI code."""
    paths=list((REPO/'python/projectmandy_catalog').glob('*.py'))
    paths += [REPO/'tools'/name for name in ('installation_catalog.py','installation_mapping.py','metadata_preparation.py','ped_model_metadata.py',
        'weapon_names_probe.py','feature_vehicle_registry.py','wardrobe_names_probe.py')]
    paths += [REPO/'python/projectmandy_wardrobe'/name for name in ('installation.py','registry.py')]
    paths += list((REPO/'data/catalogs').glob('*.json'))
    return {path.relative_to(REPO).as_posix():sha256(path)for path in sorted(paths)if path.is_file()}


@contextmanager
def preparation_lock(path, *, timeout=1800):
    """Join the existing job; only the lock owner may build a generation."""
    deadline=time.monotonic()+timeout
    while True:
        guard=context_lock(path)
        try:
            guard.__enter__()
            break
        except TimeoutError:
            if time.monotonic()>=deadline:
                raise CatalogPreparationError('Catalog preparation is still running; no duplicate reader was started') from None
    try:yield
    finally:guard.__exit__(None,None,None)


def installed_archives(game):
    """The installation's own .rpf files: linked or unreadable folders are not entered.

    Junctions are not symlinks to pathlib on Python 3.10, and a dangling one
    (left by an old backup or tool) made a recursive glob fail outright.
    """
    found, pending = [], [Path(game)]
    while pending:
        try:
            entries = list(os.scandir(pending.pop()))
        except OSError:
            continue
        for entry in entries:
            try:
                linked = entry.is_symlink() or bool(getattr(entry.stat(follow_symlinks=False), 'st_file_attributes', 0) & 0x400)
                if entry.is_dir(follow_symlinks=False):
                    if not linked:
                        pending.append(Path(entry.path))
                elif entry.name.lower().endswith('.rpf'):
                    found.append(Path(entry.path))
            except OSError:
                continue
    return sorted(found)


def archive_inventory(game):
    """Hash each directory, not hundreds of gigabytes of irrelevant payloads.

    File identity/size/write-time guard replacement; the exact encrypted archive
    directory and executable bytes guard membership and format changes. Readers
    additionally hash every metadata payload they use and check source stability.
    """
    game = Path(game).resolve()
    exe = game/'game_scarlett_master.exe'
    if not exe.is_file():
        raise CatalogPreparationError('Configured installation has no game executable')
    archives = []
    for path in installed_archives(game):
        if path.is_symlink():
            raise CatalogPreparationError('Archive symlinks require an explicitly verified installation')
        before = path.stat()
        with path.open('rb') as stream:
            header = stream.read(64)
            if len(header) != 64 or header[:4] != b'9FPR':
                raise CatalogPreparationError('Unreadable or unsupported archive: '+str(path))
            payload_start = int.from_bytes(header[4:8], 'little')
            if not 64 <= payload_start <= min(before.st_size, 256 << 20):
                raise CatalogPreparationError('Archive directory exceeds its declared bounds: '+str(path))
            digest = hashlib.sha256(header)
            remaining = payload_start-64
            while remaining:
                block = stream.read(min(remaining, 1 << 20))
                if not block:
                    raise CatalogPreparationError('Archive directory was truncated: '+str(path))
                digest.update(block); remaining -= len(block)
        after = path.stat()
        stamp = lambda stat: (stat.st_dev, stat.st_ino, stat.st_size, stat.st_mtime_ns)
        if stamp(before) != stamp(after):
            raise CatalogPreparationError('Archive changed while checking its directory: '+str(path))
        archives.append({'path': path.relative_to(game).as_posix(), 'bytes': after.st_size,
            'mtime_ns': after.st_mtime_ns, 'file_id': after.st_ino,
            'directory_bytes': payload_start, 'directory_sha256': digest.hexdigest()})
    if not archives:
        raise CatalogPreparationError('No installed RPF9 archives were found')
    return {'title_sha256': sha256(exe), 'title_bytes': exe.stat().st_size, 'archives': archives}


def validate_report(value, *, title_sha256, locale, generation=None, allow_unresolved=False,expected_archives=None):
    """Completeness is counted, not inferred from a status label or item name."""
    qualification = (allow_unresolved is True and isinstance(value,dict) and value.get('catalog_mode') == 'qualification'
        and value.get('qualification_session') is True and value.get('disposable_data') is True
        and value.get('trainer_ready') is False and value.get('coverage_complete') is False and value.get('status') == 'qualification')
    prepared=(allow_unresolved is True and isinstance(value,dict) and value.get('catalog_mode')=='prepared'
        and value.get('status')=='prepared' and value.get('prepared_metadata_only')is True
        and value.get('trainer_ready')is False and value.get('coverage_complete')is False)
    partial=qualification or prepared
    if (not isinstance(value, dict) or value.get('schema') != SCHEMA or
            value.get('version') != VERSION or value.get('title_sha256') != title_sha256 or
            value.get('locale') != locale or (not partial and (value.get('coverage_complete') is not True or
            value.get('status') != 'ready' or value.get('catalog_mode','installation') != 'installation'))):
        raise CatalogPreparationError('Catalog reader has not established complete installation coverage')
    if partial and value.get('archive_inventory_complete')is not True:
        evidence=value.get('archive_preparation')
        if (not prepared or not isinstance(expected_archives,list) or not expected_archives or
                not isinstance(evidence,dict) or set(evidence)-set(ARCHIVE_PREPARATION_FIELDS) or
                evidence.get('schema')!=SCHEMA or evidence.get('version')!=VERSION or
                evidence.get('title_sha256')!=title_sha256 or evidence.get('locale')!=locale or
                evidence.get('generation')!=value.get('generation') or
                not runtime_handoff_ready(evidence,'prepared',expected_archives)):
            raise CatalogPreparationError('Deferred prepared archives require matching installation header/handoff evidence; qualification requires complete archives')
    if generation is not None and value.get('generation') != generation:
        raise CatalogPreparationError('Catalog generation does not match the current installation')
    from projectmandy_wardrobe.installation import validate_qualifier_provenance
    try:validate_qualifier_provenance(value)
    except ValueError as error:raise CatalogPreparationError(str(error))from error
    items, domains = value.get('items'), value.get('domains')
    if not isinstance(items, list) or len(items) > 1_000_000 or not isinstance(domains, dict):
        raise CatalogPreparationError('Catalog report has no bounded item and domain inventory')
    if str(REPO/'python')not in sys.path:sys.path.insert(0,str(REPO/'python'))
    from projectmandy_catalog.prepared_names import verified_name_source
    from projectmandy_catalog.prepared_garment_names import verified_name_source as verified_garment_name_source
    bundled_clothing=None
    counts = {name: {'selectable': 0, 'non_player': 0, 'unresolved': 0} for name in DOMAINS}
    ids = set()
    for item in items:
        if not isinstance(item, dict):
            raise CatalogPreparationError('Catalog item is not an object')
        domain, disposition, ident = item.get('domain'), item.get('disposition'), item.get('id')
        if (domain not in counts or disposition not in counts[domain] or not isinstance(ident, str) or
                not ident or len(ident.encode()) > 240 or ident in ids):
            raise CatalogPreparationError('Catalog item identity/disposition is invalid or duplicated')
        ids.add(ident); counts[domain][disposition] += 1
        if disposition != 'selectable':
            if not isinstance(item.get('blockers'), list) or not item['blockers']:
                raise CatalogPreparationError('Excluded/unresolved definition has no disposition explanation')
            continue
        name = item.get('label'); source = item.get('label_source', {}); proof = item.get('proof', {})
        name_verified=verified_name_source(source,title_sha256=title_sha256)
        if domain=='wardrobe'and isinstance(source,dict)and source.get('origin')=='preparation_textstore':
            name_verified=verified_garment_name_source(source,title_sha256=title_sha256,locale=locale,label_key=source.get('key'))
        elif domain=='wardrobe'and isinstance(source,dict)and source.get('origin')=='bundled_clothing_mapping':
            from projectmandy_catalog.bundled import load
            from projectmandy_wardrobe.installation import verified_bundled_clothing_source
            if bundled_clothing is None:
                bundled_clothing={(int(row['key'],0),int(row['category'],0)):row['label']
                    for row in load('clothing',title_sha256=title_sha256,locale=locale)}
            name_verified=verified_bundled_clothing_source(item,title_sha256=title_sha256,locale=locale,entries=bundled_clothing)
        if (not isinstance(name, str) or not name.strip() or len(name.encode()) > 4096 or
                name.lower().startswith(('unknown ', 'unidentified ', 'unlabeled ')) or
                not name_verified or
                not isinstance(item.get('category'), str) or not item['category'] or
                item.get('application_mapped') is not True or
                any(proof.get(key) is not True for key in ('definition_link', 'category_link'))):
            raise CatalogPreparationError('Selectable item lacks an exact name/category/application relationship: '+ident)
        if any(key in item for key in ('pid', 'address', 'process_address', 'native_pointer', 'creation_filetime')):
            raise CatalogPreparationError('Static catalog must not persist process authority')
        if domain == 'wardrobe':
            if (item.get('body') not in ('female', 'male', 'any') or
                    any(type(item.get(key)) is not int or not 0 < item[key] < 1 << 32 for key in ('native_key', 'state', 'slot')) or
                    any(proof.get(key) is not True for key in ('state_link', 'body_link'))):
                raise CatalogPreparationError('Garment has no exact leaf/state/slot/body relationship: '+ident)
        elif domain == 'weapons':
            if (not item.get('weapon_key') or not item.get('weapon_group') or
                    not item.get('equip_model') or proof.get('equip_link') is not True):
                raise CatalogPreparationError('Weapon has no exact group/equip mapping: '+ident)
        elif not item.get('model_key') or proof.get('model_link') is not True:
            raise CatalogPreparationError('Vehicle has no exact model mapping: '+ident)
    for domain, actual in counts.items():
        row = domains.get(domain, {})
        expected = {'discovered': sum(actual.values()), 'resolved': actual['selectable'],
                    'non_player': actual['non_player'], 'unresolved': actual['unresolved']}
        if (row != expected or any(type(row.get(key)) is not int for key in expected) or
                (not partial and (not expected['discovered'] or not expected['resolved'] or expected['unresolved']))):
            raise CatalogPreparationError('Incomplete or unaccounted '+domain+' definitions')
    return value


def _read_report(path, *, expected_archives=None,**expected):
    path = Path(path)
    if not path.is_file() or path.is_symlink() or path.stat().st_size > MAX_REPORT:
        raise CatalogPreparationError('Catalog report is absent or exceeds its size bound')
    return validate_report(read_json(path),expected_archives=expected_archives, **expected)


def run_reader(reader, request, destination, *, timeout=1800, popen=subprocess.Popen):
    """Run one explicit read-only reader; a timeout never authorizes a duplicate."""
    executable = Path(reader.get('path', '')).resolve()
    if not executable.is_file() or not reader.get('sha256') or sha256(executable) != reader['sha256']:
        raise CatalogPreparationError('Build/configure the qualified installation catalog reader before launch')
    free=shutil.disk_usage(destination).free
    if free<4<<30:
        raise CatalogPreparationError(f'Catalog preparation needs4GiB free scratch space; {free:,}bytes available at {destination}. Existing valid indexes are retained.')
    request_path = destination/'request.private.json'; write_json(request_path, request)
    argv = [str(executable), '--request', str(request_path), '--output', str(destination/'catalog.private.json')]
    with (destination/'reader-console.private.log').open('xb') as log:
        child = popen(argv, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
            creationflags=0x08000000 if os.name == 'nt' else 0)
        try:
            exit_code = child.wait(timeout=timeout)
        except subprocess.TimeoutExpired:
            child.terminate()
            try: child.wait(timeout=5)
            except subprocess.TimeoutExpired: child.kill(); child.wait()
            raise CatalogPreparationError('Preparation reader reached its bounded deadline; no playable game was launched') from None
    # Exit 3 is the reader's explicit inventory-only result. A preparation-only
    # runtime snapshot may supply its remaining metadata, never playable scans.
    if exit_code not in (0,3) or not (destination/'catalog.private.json').is_file():
        log=destination/'reader-console.private.log'
        if log.is_file():
            with log.open('rb')as stream:stream.seek(max(0,log.stat().st_size-8192));tail=stream.read(8192).decode('utf8',errors='replace')
            if 'os error 112'in tail or 'not enough space'in tail.lower():
                raise CatalogPreparationError('Catalog storage filled during extraction; cached data retained. Free space before resuming; no playable game was launched.')
        raise CatalogPreparationError('Installation reader could not complete metadata resolution; inspect its report and log')


def prepare_installation(profile, *, directory=None, emit=None, runner=run_reader,runtime_prepare=None,finalizer=None):
    mode=profile.get('catalog_mode','installation')
    qualification=mode=='qualification'
    partial=mode in ('qualification','prepared')
    if mode not in ('installation','qualification','prepared'):raise CatalogPreparationError('Unsupported installed catalog mode')
    if qualification and (profile.get('qualification_session') is not True or profile.get('disposable_data') is not True):
        raise CatalogPreparationError('Qualification catalogs require an explicit qualification session and disposable data')
    root = private_path(directory or profile.get('catalog_directory', PRIVATE/'catalog-index'))/mode
    root.mkdir(parents=True, exist_ok=True)
    game = Path(profile.get('game') or profile.get('game_dir') or '').resolve()
    locale = profile.get('catalog_locale', 'en-US')
    if not isinstance(locale, str) or not locale or len(locale) > 32:
        raise CatalogPreparationError('Catalog locale is invalid')
    snapshot = archive_inventory(game)
    reader = profile.get('installation_catalog_reader', {})
    stamp = {'mapper_version': MAPPER_VERSION, 'source': snapshot, 'locale': locale,
             'reader_sha256': reader.get('sha256'),'mapping_source':mapping_identity(),'catalog_mode':mode}
    generation = _digest(stamp); folder = root/generation; index = folder/'catalog.private.json'
    expected = dict(title_sha256=snapshot['title_sha256'], locale=locale, generation=generation,
        allow_unresolved=partial,expected_archives=snapshot['archives'])
    def receipt(report,reused):
        return dict(state=mode if partial else 'ready',ready=not partial,trainer_ready=not partial,
            projection_ready=True,catalog_mode=mode,generation=generation,index_file=str(index),domains=report['domains'],
            coverage_complete=not partial,reused=reused,game_identity=dict(title_sha256=snapshot['title_sha256'],bytes=snapshot['title_bytes']))
    with preparation_lock(root/'prepare'):
        if index.exists():
            report = _read_report(index, **expected)
            return receipt(report,True)
        pending = root/('.pending-'+uuid.uuid4().hex); pending.mkdir()
        job = None
        request = dict(schema='ProjectMandy.CatalogPreparationRequest', version=1,
            game_directory=str(game), locale=locale, generation=generation, installation=snapshot,
            output_scope='Read-only metadata; no gameplay or user input; no reusable process authority')
        if emit: emit('LARP_PROGRESS Preparing installed clothing, weapons and vehicles before gameplay.', flush=True)
        try:
            runner(reader, request, pending)
            scanned=read_json(pending/'catalog.private.json')
            if scanned.get('status')!='ready':
                if scanned.get('archive_inventory_complete') is not True and not runtime_handoff_ready(scanned,mode,snapshot['archives']):
                    raise CatalogPreparationError('Archive traversal is incomplete; inspect preparation blockers')
                if runtime_prepare is None:
                    raise CatalogPreparationError('Installation metadata requires the loader-owned preparation-only runtime helper')
                # All installation file parsing precedes the runtime helper's
                # bounded export/continue rendezvous. Retain the parsed objects
                # only in this launch chain; never repeat the disk scan in-game.
                preparsed=None
                production_finalizer=finalizer is None
                if production_finalizer:
                    from installation_mapping import _metadata,finalize as finalizer
                    preparsed=_metadata(pending,emit=emit)
                # A live process is bound to this exact directory/nonce. Keep
                # rendezvous files and raw snapshot provenance outside the
                # index generation: publishing (or retaining a failed index)
                # must never rename the process's handoff directory.
                jobs=root.parent/'runtime-jobs'
                if jobs.is_symlink():raise CatalogPreparationError('Runtime preparation directory cannot be a symlink')
                jobs.mkdir(exist_ok=True)
                job=jobs/uuid.uuid4().hex;job.mkdir()
                runtime=runtime_prepare(profile,job,uuid.uuid4().hex)
                if not isinstance(runtime,dict)or runtime.get('state')!='exported':
                    raise CatalogPreparationError('Preparation-only runtime did not export a stable metadata snapshot')
                if production_finalizer:
                    finalizer(request,pending,runtime,preparsed=preparsed)
                    preparsed=None
                else:
                    # Existing custom/testing finalizers retain their3-arg API.
                    finalizer(request,pending,runtime)
            if qualification:
                ledger=read_json(pending/'catalog.private.json')
                ledger.update(catalog_mode=mode,qualification_session=True,disposable_data=True,trainer_ready=False,
                    status='qualification',coverage_complete=False)
                from installation_mapping import _write_catalog
                _write_catalog(pending/'catalog.private.json',ledger)
            elif mode=='prepared':
                ledger=read_json(pending/'catalog.private.json')
                ledger.update(catalog_mode=mode,prepared_metadata_only=True,trainer_ready=False,status=mode,coverage_complete=False)
                for key in ('qualification_session','disposable_data'):ledger.pop(key,None)
                from installation_mapping import _write_catalog
                _write_catalog(pending/'catalog.private.json',ledger)
            report = _read_report(pending/'catalog.private.json', **expected)
            if archive_inventory(game) != snapshot:
                raise CatalogPreparationError('Installation changed during catalog preparation')
            write_json(pending/'generation.private.json', stamp)
            pending.rename(folder)
        except (OSError, ValueError, subprocess.SubprocessError) as error:
            failed = root/('failed-'+uuid.uuid4().hex)
            pending.rename(failed)
            write_json(failed/'failure.private.json', {'state': 'blocked', 'generation': generation,
                'reason': str(error), 'previous_generations_preserved': True,
                'preparation_runtime_requested':job is not None,
                'midgame_discovery_fallback': False})
            if job is not None:
                write_json(job/'failure.private.json', {'state':'blocked','generation':generation,
                    'reason':str(error),'failed_index_report':str(failed/'failure.private.json'),
                    'process_ownership':'launch supervisor; no termination or restart performed here'})
            raise CatalogPreparationError(str(error), failed/'failure.private.json') from error
    return receipt(report,False)
