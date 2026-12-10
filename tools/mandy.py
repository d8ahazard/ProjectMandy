"""ProjectMandy creator CLI: game-free SDK examples and inert recipe packages."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'python'))


def store_root(value=None):
    if value: return Path(value).expanduser()
    base = os.environ.get('PROJECTMANDY_DATA_DIR') or os.environ.get('PROJECTMANDY_PRIVATE_DIR')
    if base: return Path(base).expanduser() / 'creator'
    local = os.environ.get('LOCALAPPDATA') or os.environ.get('XDG_DATA_HOME')
    return (Path(local) / 'ProjectMandy' if local else Path.home() / '.local/share/ProjectMandy') / 'creator'


def _execute(recipe, *, execute=False, approvals=(), client_id='creator-cli'):
    from projectmandy_sdk import Client, run_recipe, capability_spec
    from projectmandy_simulator import SimulatorHost
    host = SimulatorHost(context='simulator')
    requested = sorted({scope for row in recipe['steps']
                        for scope in capability_spec(row['capability']).required_permissions})
    # Preview grants exist only in this game-free simulator and submit no work.
    # Executing arbitrary packages/recipes still needs explicit approved scopes.
    granted = approvals if execute else requested
    client = Client(host, permissions=granted, client_id=client_id)
    cleanup = None
    try:
        result = run_recipe(recipe, client, execute=execute)
    finally:
        cleanup = client.close()
    return {'host': 'simulator', 'game_accessed': False,
            'permissions_requested': requested, 'permissions_approved': list(approvals) if execute else [],
            'execution': result,
            'cleanup': cleanup, 'metrics': host.metrics()}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='command', required=True)
    demo = sub.add_parser('demo', help='Preview or run the original game-free creator starter')
    demo.add_argument('--execute', action='store_true')
    sub.add_parser('capabilities', help='Print the versioned SDK action registry')
    sub.add_parser('schema', help='Print the declarative package manifest JSON schema')
    docs = sub.add_parser('api-docs', help='Generate API documentation from the registry')
    docs.add_argument('--output', required=True)
    recipe = sub.add_parser('recipe', help='Validate/preview/run typed declarative JSON')
    recipe.add_argument('operation', choices=('validate', 'plan', 'run'))
    recipe.add_argument('path'); recipe.add_argument('--execute', action='store_true')
    recipe.add_argument('--approve', action='append', default=[], metavar='PERMISSION')
    packages = sub.add_parser('package', help='Build, inspect or manage inert local packages')
    operations = packages.add_subparsers(dest='operation', required=True)
    build = operations.add_parser('build'); build.add_argument('project'); build.add_argument('--output', required=True)
    inspect = operations.add_parser('inspect'); inspect.add_argument('archive')
    install = operations.add_parser('install'); install.add_argument('archive'); install.add_argument('--root')
    for name in ('list', 'recovery'):
        p = operations.add_parser(name); p.add_argument('--root')
    for name in ('enable', 'disable', 'rollback', 'run'):
        p = operations.add_parser(name); p.add_argument('id'); p.add_argument('--root')
        if name == 'enable':
            p.add_argument('--version', required=True); p.add_argument('--context', required=True, choices=('simulator', 'local-story'))
            p.add_argument('--approve', action='append', default=[], metavar='PERMISSION')
        if name == 'run': p.add_argument('--execute', action='store_true')
    args = parser.parse_args(argv)
    try:
        from projectmandy_packages import PackageError, PackageStore, build_package, inspect_package, manifest_schema
        from projectmandy_packages.archive import read_regular
        from projectmandy_packages.manifest import json_bytes
        from projectmandy_sdk import SDKError, export_registry, validate_recipe
        if args.command == 'demo':
            path = ROOT / 'examples/creator-starter/recipe.json'
            doc = validate_recipe(json_bytes(read_regular(path, 1 << 20)))
            result = _execute(doc, execute=args.execute,
                approvals=('ui.panel', 'catalog.read', 'scene.owned', 'world.read', 'events.read'),
                client_id='creator-starter')
        elif args.command == 'capabilities': result = export_registry()
        elif args.command == 'schema': result = manifest_schema()
        elif args.command == 'api-docs':
            from projectmandy_sdk import SDK_VERSION
            registry = export_registry()
            # Registry documents are JSON-first; keep every field in the generated
            # reference rather than inventing a second hand-maintained contract.
            value = '# Mandy SDK ' + SDK_VERSION + ' API reference\n\nGenerated from the capability registry. Availability is adapter-specific.\n\n```json\n' + json.dumps(registry, indent=2, ensure_ascii=False) + '\n```\n'
            path = Path(args.output).absolute()
            if path.exists(): raise PackageError('API reference output already exists; choose a new file')
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open('x', encoding='utf-8') as stream: stream.write(value)
            result = {'state': 'generated', 'output': str(path)}
        elif args.command == 'recipe':
            doc = validate_recipe(json_bytes(read_regular(args.path, 1 << 20)))
            if args.operation == 'validate': result = {'state': 'valid', 'recipe': doc, 'executed': False}
            else:
                result = _execute(doc, execute=args.operation == 'run' and args.execute,
                                  approvals=args.approve)
        elif args.operation == 'build': result = build_package(args.project, args.output)
        elif args.operation == 'inspect': result = inspect_package(args.archive)
        else:
            store = PackageStore(store_root(args.root))
            if args.operation == 'install': result = store.install(args.archive)
            elif args.operation == 'list': result = {'packages': store.listing()}
            elif args.operation == 'recovery': result = {'recovery': store.recovery_status()}
            elif args.operation == 'enable':
                result = store.enable(args.id, args.version, context=args.context, approvals=args.approve)
            elif args.operation == 'disable': result = store.disable(args.id)
            elif args.operation == 'rollback': result = store.rollback(args.id)
            else:
                selected = store.load_enabled(args.id, context='simulator')
                result = _execute(selected['recipe'], execute=args.execute,
                                  approvals=selected['permissions'], client_id=args.id)
        print(json.dumps({'ok': True, 'result': result}, indent=2, ensure_ascii=True, allow_nan=False))
        if isinstance(result, dict) and 'execution' in result:
            cleanup = result.get('cleanup')
            if (not isinstance(cleanup, dict) or cleanup.get('closed') is not True
                    or cleanup.get('cleanup') not in ('complete', 'not-required')):
                return 3
        state = result.get('execution', {}).get('state') if isinstance(result, dict) else None
        if state in ('accepted', 'pending', 'indeterminate'): return 3
        if state in ('refused', 'cancelled', 'failed'): return 2
        return 0
    except (ImportError, OSError, ValueError, KeyError) as error:
        fallback = 'creator_install_incomplete' if isinstance(error, ImportError) else 'package_refused'
        print(json.dumps({'ok': False, 'error': {'code': getattr(error, 'code', fallback),
                                               'message': str(error)}}, ensure_ascii=True))
        return 2


if __name__ == '__main__': raise SystemExit(main())
