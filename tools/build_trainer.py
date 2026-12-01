"""Build the original Project Mandy trainer and CPU-only contract tests."""
from pathlib import Path
import argparse, datetime, hashlib, json, os, shutil, subprocess, sys

ROOT = Path(__file__).resolve().parents[1]

def focused_build(baseline_path, commands, out, env):
    """Reuse only a successful full CPU matrix; build changed presentation/observer paths."""
    baseline = json.loads(Path(baseline_path).read_text(encoding='utf-8-sig'))
    if not baseline.get('passed') or not baseline.get('plugin') or 'focused' in baseline.get('scope', '').lower():
        raise ValueError('Focused build requires a successful full trainer receipt')
    old_plugin = Path(baseline['plugin']['path'])
    sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    if not old_plugin.is_file() or sha(old_plugin) != baseline['plugin']['sha256']:
        raise ValueError('Baseline compiled plugin no longer matches its receipt')
    allowed = {'src/trainer/plugin.cpp','src/trainer/composition_port.hpp','src/trainer/display_names.hpp',
        'src/trainer/feature_catalogue.hpp','src/trainer/wardrobe_model.hpp','tests/appearance_composition_tests.cpp',
        'tests/trainer_display_names_tests.cpp','tests/trainer_feature_tests.cpp','tests/trainer_wardrobe_tests.cpp','tools/build_trainer.py'}
    changes = []
    for name, digest in baseline.get('sources', {}).items():
        relative = name.replace('\\', '/')
        source = ROOT / relative
        if not source.is_file() or sha(source) != digest:
            if relative not in allowed:
                raise ValueError('Uncovered baseline source change: ' + relative)
            changes.append(relative)
    if not baseline.get('sources'):
        raise ValueError('Full baseline receipt lacks source inputs')
    names = {'plugin.cpp','trainer_plugin_fixture.cpp','appearance_composition_tests.cpp','trainer_display_names_tests.cpp'}
    selected = [command for command in commands if any(Path(arg).name in names for arg in command)]
    if len(selected) != 4:
        raise ValueError('Focused compile set is incomplete')
    records = []
    run = lambda command: subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    passed = True
    for i, command in enumerate(selected):
        result = run(command);(out/f'focused-compile-{i+1}.log').write_bytes(result.stdout)
        records.append(dict(argv=command,exit_code=result.returncode));print(result.stdout.decode(errors='replace'),flush=True)
        if result.returncode:passed=False;break
    if passed:
        for name, command in [('composition',[str(out/'composition_tests.exe')]),('display-names',[str(out/'display_names_tests.exe')]),
            ('plugin-fixture',[str(out/'plugin_fixture.exe'),str(out/'project_mandy.asi'),str(out/'private-fixture')])]:
            result=run(command);(out/(name+'-tests.log')).write_bytes(result.stdout)
            records.append(dict(argv=command,exit_code=result.returncode));print(result.stdout.decode(errors='replace'),flush=True)
            if result.returncode:passed=False;break
    from build_host import local_headers
    compiled={Path(arg).resolve() for command in selected for arg in command if str(arg).endswith('.cpp') and Path(arg).is_file()}
    inputs=compiled|set(local_headers(compiled))|{Path(__file__).resolve()}
    receipt=dict(utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),passed=passed,
        scope='Focused CPU-only observer/presentation + actual DLL fixture; unchanged full matrix referenced separately; no title or GPU',
        baseline_receipt=str(Path(baseline_path).resolve()),baseline_sha256=sha(Path(baseline_path)),covered_changes=changes,
        commands=records,sources={str(p.relative_to(ROOT)):sha(p) for p in sorted(inputs)},
        plugin=dict(path=str(out/'project_mandy.asi'),sha256=sha(out/'project_mandy.asi')) if passed else None)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(dict(passed=passed,receipt=str(out/'receipt.json'),plugin=receipt['plugin'])))
    return 0 if passed else 1

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--focused-from', type=Path, help='Reuse an exact full receipt for observer/name-only delta verification')
    parser.add_argument('--out', default='D:/XValkyrie-cache/ProjectMandy/trainer')
    args = parser.parse_args()
    out = Path(args.out).resolve()
    if out.is_relative_to(ROOT):
        parser.error('Build artifacts must stay outside the source repository')
    out.mkdir(parents=True, exist_ok=True)
    cl = Path(shutil.which('cl.exe') or '')
    if not cl.is_file():
        parser.error('MSVC x64 cl.exe must be available on PATH')
    vc = cl.parents[3]
    kit = Path('C:/Program Files (x86)/Windows Kits/10')
    versions = sorted((p.name for p in (kit/'Include').iterdir() if (kit/'Lib'/p.name/'um/x64').is_dir()), key=lambda s: tuple(map(int,s.split('.'))))
    version = versions[-1]
    env = os.environ.copy()
    env['INCLUDE'] = ';'.join(str(p) for p in [vc/'include',kit/'Include'/version/'ucrt',kit/'Include'/version/'shared',kit/'Include'/version/'um'])
    env['LIB'] = ';'.join(str(p) for p in [vc/'lib/x64',kit/'Lib'/version/'ucrt/x64',kit/'Lib'/version/'um/x64'])
    common = [str(cl),'/nologo','/std:c++20','/EHsc','/W4','/WX','/MT','/O2','/utf-8']
    commands = [common+[str(ROOT/'tests/trainer_model_tests.cpp'),'/Fo:trainer_tests.obj','/Fe:trainer_tests.exe'],
                common+['/LD',str(ROOT/'src/trainer/plugin.cpp'),'/Fo:plugin.obj','/Fe:project_mandy.asi','/link','/OUT:project_mandy.asi','kernel32.lib'],
                common+[str(ROOT/'tests/trainer_plugin_fixture.cpp'),'/Fo:plugin_fixture.obj','/Fe:plugin_fixture.exe'],
                common+[str(ROOT/'tests/trainer_selective_tests.cpp'),'/Fo:selective_tests.obj','/Fe:selective_tests.exe'],
                common+[str(ROOT/'tests/trainer_wardrobe_tests.cpp'),'/Fo:wardrobe_tests.obj','/Fe:wardrobe_tests.exe'],
                common+[str(ROOT/'tests/trainer_garment_tests.cpp'),'/Fo:garment_tests.obj','/Fe:garment_tests.exe'],
                common+[str(ROOT/'tests/trainer_actor_target_tests.cpp'),'/Fo:actor_target_tests.obj','/Fe:actor_target_tests.exe'],
                common+[str(ROOT/'tests/trainer_wardrobe_flow_tests.cpp'),'/Fo:wardrobe_flow_tests.obj','/Fe:wardrobe_flow_tests.exe'],
                common+[str(ROOT/'tests/trainer_npc_wardrobe_tests.cpp'),'/Fo:npc_wardrobe_tests.obj','/Fe:npc_wardrobe_tests.exe'],
                common+[str(ROOT/'tests/trainer_original_wardrobe_tests.cpp'),'/Fo:original_wardrobe_tests.obj','/Fe:original_wardrobe_tests.exe'],
                common+[str(ROOT/'tests/appearance_session_baseline_tests.cpp'),'/Fo:session_baseline_tests.obj','/Fe:session_baseline_tests.exe'],
                common+[str(ROOT/'tests/trainer_input_tests.cpp'),'/Fo:input_tests.obj','/Fe:input_tests.exe'],
                common+[str(ROOT/'tests/trainer_navigation_tests.cpp'),'/Fo:navigation_tests.obj','/Fe:navigation_tests.exe'],
                common+[str(ROOT/'tests/trainer_feature_tests.cpp'),'/Fo:feature_tests.obj','/Fe:feature_tests.exe'],
                common+[str(ROOT/'tests/trainer_weapon_swap_tests.cpp'),'/Fo:weapon_swap_tests.obj','/Fe:weapon_swap_tests.exe'],
                common+[str(ROOT/'tests/trainer_owned_armor_tests.cpp'),'/Fo:owned_armor_tests.obj','/Fe:owned_armor_tests.exe'],
                common+[str(ROOT/'tests/trainer_armor_profile_tests.cpp'),'/Fo:armor_profile_tests.obj','/Fe:armor_profile_tests.exe'],
                common+['/DPM_FEATURE_TEST',str(ROOT/'src/features/item_thunk_host.cpp'),str(ROOT/'tests/trainer_item_host_tests.cpp'),'/Fe:item_host_tests.exe','/link','bcrypt.lib'],
                common+[str(ROOT/'tests/appearance_composition_tests.cpp'),'/Fo:composition_tests.obj','/Fe:composition_tests.exe'],
                common+[str(ROOT/'tests/appearance_source_provenance_tests.cpp'),'/Fo:source_provenance_tests.obj','/Fe:source_provenance_tests.exe'],
                common+[str(ROOT/'tests/appearance_mandy_composition_tests.cpp'),'/Fo:mandy_composition_tests.obj','/Fe:mandy_composition_tests.exe'],
                common+[str(ROOT/'tests/appearance_clothing_leaf_tests.cpp'),'/Fo:clothing_leaf_tests.obj','/Fe:clothing_leaf_tests.exe'],
                common+[str(ROOT/'tests/appearance_clothing_remove_tests.cpp'),'/Fo:clothing_remove_tests.obj','/Fe:clothing_remove_tests.exe'],
                common+[str(ROOT/'tests/vehicle_reference_tests.cpp'),'/Fo:vehicle_reference_tests.obj','/Fe:vehicle_reference_tests.exe'],
                common+[str(ROOT/'tests/trainer_appearance_persistence_tests.cpp'),'/Fo:appearance_persistence_tests.obj','/Fe:appearance_persistence_tests.exe'],
                common+[str(ROOT/'tests/scene_actor_census_tests.cpp'),'/Fo:scene_actor_census_tests.obj','/Fe:scene_actor_census_tests.exe'],
                common+[str(ROOT/'tests/trainer_display_names_tests.cpp'),'/Fo:display_names_tests.obj','/Fe:display_names_tests.exe'],
                common+[str(ROOT/'tests/trainer_wardrobe_source_preflight_tests.cpp'),'/Fo:wardrobe_source_preflight_tests.obj','/Fe:wardrobe_source_preflight_tests.exe']]
    if args.focused_from:
        return focused_build(args.focused_from,commands,out,env)
    rows = []
    passed = True
    for i, command in enumerate(commands):
        r = subprocess.run(command, cwd=out, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (out/f'compile-{i+1}.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        if r.returncode:
            passed = False
            break
    if passed:
        r = subprocess.run([str(out/'trainer_tests.exe')], cwd=out, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (out/'cpu-tests.log').write_bytes(r.stdout)
        rows.append({'argv':[str(out/'trainer_tests.exe')],'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    if passed:
        command = [str(out/'selective_tests.exe')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/'selective-tests.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    if passed:
        command = [str(out/'wardrobe_tests.exe')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/'wardrobe-tests.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    if passed:
        command = [str(out/'garment_tests.exe')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/'garment-tests.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    if passed:
        command = [str(out/'wardrobe_flow_tests.exe')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/'wardrobe-flow-tests.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    for name in ('actor_target','input','navigation','feature','weapon_swap','owned_armor','armor_profile','item_host','composition','source_provenance','mandy_composition','clothing_remove','vehicle_reference','npc_wardrobe','session_baseline','original_wardrobe','appearance_persistence','scene_actor_census','display_names','wardrobe_source_preflight'):
        if not passed:break
        command = [str(out/f'{name}_tests.exe')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/f'{name}-tests.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    if passed:
        command = [sys.executable,'-B',str(ROOT/'tests/trainer_qualification_tests.py')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/'qualification-tests.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    if passed:
        command = [sys.executable,'-B',str(ROOT/'tests/trainer_feature_tools_tests.py')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/'feature-tools-tests.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    if passed:
        command = [sys.executable,'-B',str(ROOT/'tests/test_menu_gameplay.py')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/'menu-gameplay-tests.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    if passed:
        command = [str(out/'plugin_fixture.exe'),str(out/'project_mandy.asi'),str(out/'private-fixture')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/'plugin-fixture.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    if passed:
        command = [str(out/'clothing_leaf_tests.exe')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/'clothing-leaf-tests.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    from build_host import local_headers
    compiled={Path(arg).resolve() for command in commands for arg in command if str(arg).endswith('.cpp') and Path(arg).is_file() and Path(arg).resolve().is_relative_to(ROOT)}
    inputs=compiled|set(local_headers(compiled))|{Path(__file__).resolve(),ROOT/'tools/build_host.py',ROOT/'tools/qualify_trainer.py',ROOT/'tools/qualify_features.py',ROOT/'tools/feature_catalogue.py',ROOT/'tools/navigation_qualification.py',ROOT/'tools/menu.py',ROOT/'tests/test_menu_gameplay.py',ROOT/'tests/trainer_qualification_tests.py',ROOT/'tests/trainer_feature_tools_tests.py'}
    inputs|={ROOT/'tools/weapon_swap_qualification.py',ROOT/'tools/start_feature_qualifier.py'}
    receipt = {'utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),'passed':passed,'scope':'CPU-only original trainer compilation and mocked native/transport tests; no game or GPU',
               'commands':rows,'sources':{str(p.relative_to(ROOT)):sha(p) for p in sorted(inputs)},
               'plugin':{'path':str(out/'project_mandy.asi'),'sha256':sha(out/'project_mandy.asi')} if passed else None}
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({'passed':passed,'receipt':str(out/'receipt.json'),'plugin':receipt['plugin']}))
    return 0 if passed else 1

if __name__ == '__main__':
    raise SystemExit(main())
