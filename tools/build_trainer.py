"""Build the original Project Mandy trainer and CPU-only contract tests."""
from pathlib import Path
import argparse, datetime, hashlib, json, os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pm_runtime import PRIVATE

ROOT = Path(__file__).resolve().parents[1]

def physics_preparation_proof_tests():
    """Mandatory detach proof, plus a prop proof fixture when source supplies it."""
    result = [ROOT/'tests/test_ped_detach_qualification.py',ROOT/'tests/test_animal_combat_qualification.py',ROOT/'tests/test_native_prompt_qualification.py',ROOT/'tests/test_reticle_vehicle_entry_qualification.py',ROOT/'tests/test_camera_wake_callback.py',ROOT/'tests/test_candidate_pair_qualification.py',ROOT/'tests/test_replacement_source_lifecycle.py',ROOT/'tests/test_animal_input_probe_cadence.py']
    optional = ROOT/'tests/test_prop_activation_qualification.py'
    if optional.is_file():result.append(optional)
    return result

def focused_build(baseline_path, commands, out, env, jobs=3):
    """Reuse a full matrix, with explicit regression builds for changed paths."""
    from check_integration import check
    head=check()
    baseline = json.loads(Path(baseline_path).read_text(encoding='utf-8-sig'))
    if not baseline.get('passed') or not baseline.get('plugin') or 'focused' in baseline.get('scope', '').lower():
        raise ValueError('Focused build requires a successful full trainer receipt')
    old_plugin = Path(baseline['plugin']['path'])
    sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    if not old_plugin.is_file() or sha(old_plugin) != baseline['plugin']['sha256']:
        raise ValueError('Baseline compiled plugin no longer matches its receipt')
    allowed = {'tools/native_binding_preparation.py','tests/test_licensed_native_binding_preparation.py','tests/test_native_binding_preparation.py','src/trainer/script_task_status.hpp','tools/animal_attack_qualification.py','src/trainer/animal_combat.hpp','src/trainer/native_control_hints.hpp','tools/native_prompt_qualification.py','tools/animal_combat_qualification.py','tests/test_native_prompt_qualification.py','tests/test_animal_combat_qualification.py','src/trainer/animal_attack.hpp','tests/trainer_animal_attack_tests.cpp','src/trainer/plugin.cpp','src/trainer/user_models.hpp','src/trainer/gameplay_controls_hud.hpp','src/trainer/native_gameplay_prompts.hpp','tests/gameplay_controls_hud_tests.cpp','src/trainer/composition.hpp','src/trainer/composition_port.hpp','src/trainer/display_names.hpp',
        'src/trainer/feature_catalogue.hpp','src/trainer/wardrobe_model.hpp','tests/appearance_composition_tests.cpp',
        'tests/trainer_display_names_tests.cpp','tests/trainer_feature_tests.cpp','tests/trainer_model_tests.cpp','tests/trainer_wardrobe_tests.cpp','tests/trainer_plugin_fixture.cpp','tools/build_trainer.py',
        'src/trainer/navigation.hpp','src/trainer/sandbox_native.hpp','src/trainer/sandbox_observation.hpp','tests/trainer_sandbox_observation_tests.cpp','src/trainer/sandbox_motion.hpp','src/trainer/feature_qualification.hpp',
        'src/features/spawn_controller.hpp','tests/spawn_controller_tests.cpp','src/trainer/sandbox_test_target.hpp','tests/trainer_sandbox_test_target_tests.cpp','src/trainer/player_transform.hpp','tests/player_transform_tests.cpp','tools/player_transform_qualification.py','tests/test_player_transform_qualification.py',
        'src/trainer/super_jump.hpp','tests/trainer_super_jump_tests.cpp','src/trainer/telekinesis_limits.hpp',
        'src/trainer/air_dash.hpp','tests/trainer_air_dash_tests.cpp','src/trainer/air_steering.hpp','tests/trainer_air_steering_tests.cpp',
        'src/trainer/world_vehicle_controls.hpp','tests/trainer_world_vehicle_tests.cpp','tests/trainer_vehicle_service_model_tests.cpp','src/trainer/feature_job_gate.hpp','tests/trainer_feature_job_gate_tests.cpp',
        'tools/vehicle_controls_qualification.py','tests/test_vehicle_controls_qualification.py',
        'src/trainer/force_blast.hpp','src/trainer/force_blast_native.hpp','tests/trainer_force_blast_tests.cpp',
        'src/trainer/animal_loadout.hpp','tests/trainer_animal_loadout_tests.cpp','tests/trainer_dynamic_native_tests.cpp','tools/animal_loadout_qualification.py','tools/start_feature_qualifier.py','tests/test_animal_loadout_qualification.py',
        'src/trainer/ped_physics_preparation.hpp','tests/ped_physics_preparation_tests.cpp','tools/ped_physics_preparation_qualification.py',
        'src/trainer/ped_detach_preparation.hpp','tests/ped_detach_preparation_tests.cpp','tools/ped_detach_qualification.py','tests/test_ped_detach_qualification.py',
        'src/trainer/prop_activation.hpp','tests/prop_activation_tests.cpp','tools/prop_activation_qualification.py','tests/test_prop_activation_qualification.py',
        'src/trainer/physics_impulse.hpp','tests/physics_impulse_tests.cpp','tools/physics_impulse_qualification.py','tests/test_physics_impulse_qualification.py',
        'src/trainer/menu_input.hpp','tests/trainer_input_tests.cpp','tests/trainer_body_shape_tests.cpp',
        'src/trainer/bed_observation.hpp','src/trainer/live_game_test.hpp','tools/live_game.py','tests/trainer_actor_target_tests.cpp',
        'src/trainer/catalogue_features.hpp','src/trainer/trainer_model.hpp',
        'tests/trainer_navigation_tests.cpp','tests/trainer_sandbox_tests.cpp','tests/trainer_native_target_tests.cpp','src/trainer/camera_target_probe.hpp',
        'src/trainer/script_owner_lookup.hpp','tests/script_owner_lookup_tests.cpp',
        'src/trainer/wardrobe_recovery.hpp',
        'src/trainer/clothing_leaf_controller.hpp','tests/appearance_clothing_leaf_tests.cpp',
        'src/trainer/clothing_leaf_port.hpp','src/appearance/composition_bridge.hpp','tests/trainer_leaf_baseline_tests.cpp',
        'tools/menu.py','tests/test_menu_gameplay.py',
        'tools/navigation_qualification.py','tools/sandbox_qualification.py','tests/test_sandbox_qualification.py','tools/qualify_features.py'}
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
    hud_delta=any(path in changes for path in ('src/trainer/gameplay_controls_hud.hpp','src/trainer/native_gameplay_prompts.hpp','tests/gameplay_controls_hud_tests.cpp'))
    seat_delta=any(path in changes for path in ('src/trainer/bed_observation.hpp','src/trainer/live_game_test.hpp','tests/trainer_actor_target_tests.cpp'))
    if seat_delta:names.add('trainer_actor_target_tests.cpp')
    input_delta=any(p in changes for p in ('src/trainer/menu_input.hpp','tests/trainer_input_tests.cpp'))
    if input_delta:names.update(('trainer_input_tests.cpp','trainer_native_input_tests.cpp','trainer_input_capture_tests.cpp'))
    if 'tests/trainer_body_shape_tests.cpp' in changes:names.add('trainer_body_shape_tests.cpp')
    if hud_delta:names.add('gameplay_controls_hud_tests.cpp')
    animal_attack_delta=any(path in changes for path in ('src/trainer/animal_attack.hpp','tests/trainer_animal_attack_tests.cpp'))
    if animal_attack_delta:names.add('trainer_animal_attack_tests.cpp')
    owner_delta=any(path in changes for path in allowed if path.startswith(('src/trainer/player_transform','tests/player_transform','tools/player_transform_qualification','src/trainer/navigation','src/trainer/sandbox','src/trainer/super_jump','src/trainer/force_blast','src/trainer/physics_impulse','src/trainer/camera_target','src/trainer/feature_qualification','src/trainer/catalogue_features','src/trainer/trainer_model','tests/trainer_navigation','tests/trainer_sandbox','tests/trainer_super_jump','tests/trainer_force_blast','tests/trainer_native_target','tools/navigation_qualification','tools/sandbox_qualification','tools/qualify_features','src/trainer/script_owner_lookup','tests/script_owner_lookup')))
    owner_delta=owner_delta or any(path.startswith(('src/trainer/ped_detach','src/trainer/prop_activation','src/trainer/ped_physics_preparation','src/trainer/animal_loadout','tests/ped_detach','tests/prop_activation','tests/ped_physics_preparation','tests/trainer_animal_loadout','tests/trainer_dynamic_native','tests/test_ped_detach','tests/test_prop_activation','tools/ped_detach','tools/prop_activation','tools/ped_physics_preparation','tools/animal_loadout')) for path in changes)
    if owner_delta:names|={'trainer_animal_combat_tests.cpp','gameplay_controls_hud_tests.cpp','trainer_sandbox_observation_tests.cpp','player_transform_tests.cpp','trainer_vehicle_service_model_tests.cpp','trainer_air_dash_tests.cpp','trainer_air_steering_tests.cpp','trainer_world_vehicle_tests.cpp','trainer_feature_job_gate_tests.cpp','trainer_navigation_tests.cpp','trainer_sandbox_tests.cpp','trainer_native_target_tests.cpp','trainer_super_jump_tests.cpp','trainer_force_blast_tests.cpp','trainer_force_slam_tests.cpp','physics_impulse_tests.cpp','ped_physics_preparation_tests.cpp','ped_detach_preparation_tests.cpp','prop_activation_tests.cpp','trainer_animal_loadout_tests.cpp','trainer_dynamic_native_tests.cpp','trainer_feature_tests.cpp','script_owner_lookup_tests.cpp'}
    clothing_delta=any(path.startswith(('src/trainer/wardrobe','tests/trainer_wardrobe','src/trainer/trainer_model','src/trainer/clothing_leaf_controller','tests/appearance_clothing_leaf'))for path in changes)
    if clothing_delta:names|={'trainer_wardrobe_tests.cpp','trainer_model_tests.cpp'}
    leaf_delta=any(path in changes for path in ('src/trainer/clothing_leaf_controller.hpp','tests/appearance_clothing_leaf_tests.cpp'))
    if leaf_delta:names.add('appearance_clothing_leaf_tests.cpp')
    source_delta=any(path in changes for path in ('src/trainer/clothing_leaf_port.hpp','src/trainer/composition_port.hpp','src/appearance/composition_bridge.hpp','tests/trainer_leaf_baseline_tests.cpp'))
    if source_delta:names.add('trainer_leaf_baseline_tests.cpp')
    menu_delta=any(path in changes for path in ('tools/menu.py','tests/test_menu_gameplay.py'))
    spawn_delta=any(path in changes for path in ('src/features/spawn_controller.hpp','tests/spawn_controller_tests.cpp'))
    target_delta=any(path in changes for path in ('src/trainer/sandbox_test_target.hpp','tests/trainer_sandbox_test_target_tests.cpp'))
    if spawn_delta:names.add('spawn_controller_tests.cpp')
    if target_delta:names.add('trainer_sandbox_test_target_tests.cpp')
    selected = [command for command in commands if any(Path(arg).name in names for arg in command)]
    if len(selected) != len(names):
        raise ValueError('Focused compile set is incomplete')
    records = []
    run = lambda command: subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    passed = True
    def compile_focused(index_command):
        i,command=index_command;result=run(command)
        (out/f'focused-compile-{i+1}.log').write_bytes(result.stdout)
        return i,command,result
    # All commands have independent /Fo and /Fe outputs, as in the full matrix.
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        compiled=list(pool.map(compile_focused,enumerate(selected)))
    for i,command,result in sorted(compiled):
        records.append(dict(argv=command,exit_code=result.returncode))
        print(f'Focused compilation {i+1}/{len(selected)}: exit {result.returncode}',flush=True)
        if result.returncode:print(result.stdout.decode(errors='replace'),flush=True);passed=False
    if passed:
        checks=[('composition',[str(out/'composition_tests.exe')]),('display-names',[str(out/'display_names_tests.exe')]),
            ('plugin-fixture',[str(out/'plugin_fixture.exe'),str(out/'project_mandy.asi'),str(out/'private-fixture')])]
        if seat_delta:checks.append(('actor-target',[str(out/'actor_target_tests.exe')]))
        if input_delta:checks += [(name,[str(out/(name+'.exe'))])for name in ('input_tests','trainer_native_input_tests','input_capture_tests')]
        if 'tests/trainer_body_shape_tests.cpp' in changes:checks.append(('body-shape',[str(out/'trainer_body_shape_tests.exe')]))
        if owner_delta:checks += [('animal-combat',[str(out/'animal_combat_tests.exe')]),('gameplay-hud',[str(out/'gameplay_controls_hud_tests.exe')]),('navigation',[str(out/'navigation_tests.exe')]),('sandbox',[str(out/'trainer_sandbox_tests.exe')]),
            ('native-targets',[str(out/'trainer_native_target_tests.exe')]),('sandbox-observation',[str(out/'trainer_sandbox_observation_tests.exe')]),
            ('super-jump',[str(out/'trainer_super_jump_tests.exe')]),('player-transform',[str(out/'player_transform_tests.exe')]),
            ('player-transform-qualification',[sys.executable,'-B',str(ROOT/'tests/test_player_transform_qualification.py')]),
            ('air-dash',[str(out/'trainer_air_dash_tests.exe')]),('air-steering',[str(out/'trainer_air_steering_tests.exe')]),
            ('world-vehicle',[str(out/'trainer_world_vehicle_tests.exe')]),('vehicle-service-model',[str(out/'trainer_vehicle_service_model_tests.exe')]),('feature-job-gate',[str(out/'trainer_feature_job_gate_tests.exe')]),
            ('vehicle-controls-qualification',[sys.executable,'-B',str(ROOT/'tests/test_vehicle_controls_qualification.py')]),
            ('force-blast',[str(out/'trainer_force_blast_tests.exe')]),
            ('force-slam',[str(out/'trainer_force_slam_tests.exe')]),
            ('dynamic-native',[str(out/'dynamic_native_tests.exe')]),('animal-loadout',[str(out/'animal_loadout_tests.exe')]),('animal-loadout-proof',[sys.executable,'-B',str(ROOT/'tests/test_animal_loadout_qualification.py')]),
            ('ped-physics-preparation',[str(out/'ped_physics_preparation_tests.exe')]),('physics-impulse',[str(out/'physics_impulse_tests.exe')]),('physics-impulse-qualification',[sys.executable,'-B',str(ROOT/'tests/test_physics_impulse_qualification.py')]),
            ('ped-detach-preparation',[str(out/'ped_detach_preparation_tests.exe')]),('prop-activation',[str(out/'prop_activation_tests.exe')]),
            ('features',[str(out/'feature_tests.exe')]),('owner-lookup',[str(out/'script_owner_lookup_tests.exe')]),
            ('owner-qualification',[sys.executable,'-B',str(ROOT/'tests/test_navigation_qualification.py')]),
            ('sandbox-qualification',[sys.executable,'-B',str(ROOT/'tests/test_sandbox_qualification.py')])]
        if owner_delta:checks += [(source.stem,[sys.executable,'-B',str(source)])for source in physics_preparation_proof_tests()]
        if hud_delta and not owner_delta:checks += [('gameplay-hud',[str(out/'gameplay_controls_hud_tests.exe')])]
        if clothing_delta:checks += [('wardrobe',[str(out/'wardrobe_tests.exe')]),('trainer',[str(out/'trainer_tests.exe')])]
        if leaf_delta:checks += [('clothing-leaf',[str(out/'clothing_leaf_tests.exe')])]
        if source_delta:checks += [('leaf-baseline',[str(out/'trainer_leaf_baseline_tests.exe')])]
        if menu_delta:checks += [('menu-gameplay',[sys.executable,'-B',str(ROOT/'tests/test_menu_gameplay.py')])]
        if spawn_delta:checks += [('spawn-controller',[str(out/'spawn_controller_tests.exe')])]
        if target_delta:checks += [('test-target',[str(out/'sandbox_test_target_tests.exe')])]
        if animal_attack_delta:checks += [('animal-attack',[str(out/'animal_attack_tests.exe')])]
        for name, command in checks:
            result=run(command);(out/(name+'-tests.log')).write_bytes(result.stdout)
            records.append(dict(argv=command,exit_code=result.returncode));print(result.stdout.decode(errors='replace'),flush=True)
            if result.returncode:passed=False;break
    from build_host import local_headers
    compiled={Path(arg).resolve() for command in selected for arg in command if str(arg).endswith('.cpp') and Path(arg).is_file()}
    inputs=compiled|set(local_headers(compiled))|{Path(__file__).resolve()}
    if menu_delta:inputs|={ROOT/'tools/menu.py',ROOT/'tests/test_menu_gameplay.py'}
    if owner_delta:inputs|={ROOT/'tools/qualify_features.py',ROOT/'tools/navigation_qualification.py',ROOT/'tests/test_navigation_qualification.py',ROOT/'tools/sandbox_qualification.py',ROOT/'tests/test_sandbox_qualification.py'}
    if owner_delta:inputs|={ROOT/'tools/animal_loadout_qualification.py',ROOT/'tools/start_feature_qualifier.py',ROOT/'tests/test_animal_loadout_qualification.py'}
    if owner_delta:inputs|={ROOT/'tools/physics_impulse_qualification.py',ROOT/'tools/ped_physics_preparation_qualification.py',ROOT/'tests/test_physics_impulse_qualification.py'}
    if owner_delta:inputs|={ROOT/'tools/ped_detach_qualification.py',ROOT/'tools/prop_activation_qualification.py',*physics_preparation_proof_tests()}
    if owner_delta:inputs|={ROOT/'tools/player_transform_qualification.py',ROOT/'tools/vehicle_hop_qualification.py',ROOT/'tools/vehicle_controls_qualification.py',ROOT/'tests/test_player_transform_qualification.py',ROOT/'tests/test_vehicle_controls_qualification.py'}
    if owner_delta:
        from native_binding_preparation import CONTRACT_FILES
        inputs|={ROOT/'tools'/name for name in CONTRACT_FILES}|{ROOT/'tools/native_binding_preparation.py'}
    source_unchanged=check()==head;passed=passed and source_unchanged
    receipt=dict(utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),passed=passed,source_commit=head,source_unchanged=source_unchanged,
        scope='Focused CPU-only observer/presentation'+(' and story actor tests' if seat_delta else '')+(' and navigation/sandbox/feature regressions'if owner_delta else'')+(' and wardrobe/trainer regressions'if clothing_delta else'')+' + actual DLL fixture; unchanged full matrix referenced separately; no title or GPU',
        baseline_receipt=str(Path(baseline_path).resolve()),baseline_sha256=sha(Path(baseline_path)),covered_changes=changes,compile_jobs=jobs,
        commands=records,sources={str(p.relative_to(ROOT)):sha(p) for p in sorted(inputs)},
        plugin=dict(path=str(out/'project_mandy.asi'),sha256=sha(out/'project_mandy.asi')) if passed else None)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(dict(passed=passed,receipt=str(out/'receipt.json'),plugin=receipt['plugin'])))
    return 0 if passed else 1

def main():
    from check_integration import check
    head=check()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--focused-from', type=Path, help='Reuse an exact full receipt for observer/name-only delta verification')
    parser.add_argument('--out', default=str(PRIVATE/'trainer'))
    parser.add_argument('--jobs',type=int,default=3,choices=range(1,9),help='Independent native compilation workers; tests remain ordered')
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
    common = [str(cl),'/nologo','/bigobj','/std:c++20','/EHsc','/W4','/WX','/MT','/O2','/utf-8']
    commands = [common+[str(ROOT/'tests/trainer_model_tests.cpp'),'/Fo:trainer_tests.obj','/Fe:trainer_tests.exe'],
                common+['/LD',str(ROOT/'src/trainer/plugin.cpp'),'/Fo:plugin.obj','/Fe:project_mandy.asi','/link','/OUT:project_mandy.asi','kernel32.lib','user32.lib'],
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
                common+[str(ROOT/'tests/trainer_input_capture_tests.cpp'),'/Fo:input_capture_tests.obj','/Fe:input_capture_tests.exe'],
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
    # Full-matrix coverage for item controls, lifecycle, and native UI contracts.
    # These are CPU-only fixtures; no title process is started by these suites.
    extra_cpu = (
        ('gameplay_controls_hud_tests','gameplay_controls_hud'),
        ('trainer_diagnostic_action_lease_tests', 'trainer_diagnostic_action_lease'),
        ('trainer_leaf_baseline_tests', 'trainer_leaf_baseline'),
        ('trainer_replacement_identity_tests', 'trainer_replacement_identity'),
        ('replacement_source_reacquisition_tests','replacement_source_reacquisition'),
        ('trainer_prepared_wardrobe_tests', 'trainer_prepared_wardrobe'),
        ('trainer_native_menu_tree_tests', 'trainer_native_menu_tree'),
        ('trainer_native_input_tests', 'trainer_native_input'),
        ('trainer_cheats_tests', 'trainer_cheats'),
        ('trainer_search_tests', 'trainer_search'),
        ('wardrobe_lifecycle_tests', 'wardrobe_lifecycle'),
        ('trainer_stats_tests', 'trainer_stats'),
        ('trainer_native_request_tests', 'trainer_native_request'),
        ('trainer_feature_job_gate_tests', 'trainer_feature_job_gate'),
        ('trainer_menu_presentation_tests', 'trainer_menu_presentation'),
        ('scripthook_core_contract_tests', 'scripthook_core_contract'),
        ('spawn_controller_tests', 'spawn_controller'),
        ('trainer_sandbox_tests', 'trainer_sandbox'),
        ('trainer_native_target_tests', 'trainer_native_target'),
        ('trainer_sandbox_observation_tests','trainer_sandbox_observation'),
        ('trainer_sandbox_test_target_tests','sandbox_test_target'),
        ('trainer_super_jump_tests', 'trainer_super_jump'),
        ('trainer_air_dash_tests', 'trainer_air_dash'),
        ('trainer_neo_flight_tests', 'trainer_neo_flight'),
        ('trainer_air_steering_tests', 'trainer_air_steering'),
        ('trainer_vehicle_hop_tests', 'trainer_vehicle_hop'),
        ('trainer_power_session_tests', 'trainer_power_session'),
        ('player_transform_tests', 'player_transform'),
        ('player_handoff_vm_tests', 'player_handoff_vm'),
        ('player_handoff_schedule_queue_tests','player_handoff_schedule_queue'),
        ('trainer_force_blast_tests', 'trainer_force_blast'),
        ('trainer_force_slam_tests', 'trainer_force_slam'),
        ('power_crime_tests', 'power_crime'),
        ('trainer_lightning_tests', 'lightning'),
        ('trainer_police_response_tests', 'police_response'),
        ('police_observation_tests', 'police_observation'),
        ('protected_story_actors_tests', 'protected_story_actors'),
        ('camera_aim_tests', 'camera_aim'),
        ('camera_wake_tests', 'camera_wake'),
        ('trainer_story_stats_tests', 'story_stats'),
        ('powers_kit_tests', 'powers_kit'),
        ('reticle_vehicle_entry_tests', 'reticle_vehicle_entry'),
        ('physics_impulse_tests', 'physics_impulse'),
        ('ped_physics_preparation_tests', 'ped_physics_preparation'),
        ('ped_detach_preparation_tests', 'ped_detach_preparation'),
        ('prop_activation_tests', 'prop_activation'),
        ('trainer_animal_loadout_tests', 'animal_loadout'),
        ('trainer_animal_attack_tests', 'animal_attack'),
        ('trainer_animal_combat_tests', 'animal_combat'),
        ('trainer_nearby_doors_tests', 'nearby_doors'),
        ('trainer_power_contact_tests', 'power_contact'),
        ('trainer_dynamic_native_tests', 'dynamic_native'),
        ('trainer_world_vehicle_tests', 'trainer_world_vehicle'),
        ('trainer_vehicle_service_model_tests', 'trainer_vehicle_service_model'),
        ('script_owner_lookup_tests', 'script_owner_lookup'),
        ('trainer_body_shape_tests', 'trainer_body_shape'),
        ('live_wallet_heat_tests', 'live_wallet_heat'),
    )
    commands.extend(common+[str(ROOT/'tests'/(source+'.cpp')),f'/Fo:{output}_tests.obj',f'/Fe:{output}_tests.exe']
                    for source,output in extra_cpu)
    commands.append(common+[str(ROOT/'tests/trainer_menu_navigation_tests.cpp'),'/Fo:menu_navigation_tests.obj','/Fe:menu_navigation_tests.exe'])
    commands.append(common+[str(ROOT/'tests/trainer_native_menu_view_tests.cpp'),'/Fo:native_menu_view_tests.obj','/Fe:native_menu_view_tests.exe'])
    commands.append(common+[str(ROOT/'tests/trainer_native_menu_command_tests.cpp'),'/Fo:native_menu_command_tests.obj','/Fe:native_menu_command_tests.exe'])
    if args.focused_from:
        return focused_build(args.focused_from,commands,out,env,args.jobs)
    rows = []
    passed = True
    def compile_one(index_command):
        i,command=index_command
        r = subprocess.run(command, cwd=out, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (out/f'compile-{i+1}.log').write_bytes(r.stdout)
        print(f'Native compilation {i+1}/{len(commands)} finished; exit {r.returncode}',flush=True)
        return command,r
    # Every command has its own object/executable outputs and no compile-time
    # dependency on another command. Keep deterministic result/test ordering.
    with ThreadPoolExecutor(max_workers=args.jobs)as pool:
        compiled_results=list(pool.map(compile_one,enumerate(commands)))
    for command,r in compiled_results:
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        if r.returncode:
            passed = False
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
    for name in ('native_menu_command','native_menu_view','menu_navigation','actor_target','input','navigation','feature','weapon_swap','owned_armor','armor_profile','item_host','composition','source_provenance','mandy_composition','clothing_remove','vehicle_reference','npc_wardrobe','session_baseline','original_wardrobe','appearance_persistence','scene_actor_census','display_names','wardrobe_source_preflight'):
        if not passed:break
        command = [str(out/f'{name}_tests.exe')]
        r = subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/f'{name}-tests.log').write_bytes(r.stdout)
        rows.append({'argv':command,'exit_code':r.returncode})
        print(r.stdout.decode(errors='replace'))
        passed = r.returncode == 0
    for _,name in extra_cpu:
        if not passed:break
        command=[str(out/f'{name}_tests.exe')]
        result=subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/f'{name}-tests.log').write_bytes(result.stdout)
        rows.append({'argv':command,'exit_code':result.returncode})
        print(result.stdout.decode(errors='replace'))
        passed=result.returncode==0
    for proof in physics_preparation_proof_tests():
        if not passed:break
        command=[sys.executable,'-B',str(proof)]
        result=subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/(proof.stem+'-tests.log')).write_bytes(result.stdout)
        rows.append({'argv':command,'exit_code':result.returncode})
        print(result.stdout.decode(errors='replace'))
        passed=result.returncode==0
    if passed:
        command=[sys.executable,'-B',str(ROOT/'tests/test_weapon_audit.py')]
        result=subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        (out/'weapon-audit-tests.log').write_bytes(result.stdout)
        rows.append({'argv':command,'exit_code':result.returncode})
        print(result.stdout.decode(errors='replace'))
        passed=result.returncode==0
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
        for name in ('input_tests','input_capture_tests'):
            command=[str(out/(name+'.exe'))]
            result=subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            (out/(name+'.log')).write_bytes(result.stdout);rows.append({'argv':command,'exit_code':result.returncode})
            print(result.stdout.decode(errors='replace'))
            if result.returncode:passed=False;break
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
    inputs|={ROOT/'tools/weapon_swap_qualification.py',ROOT/'tools/start_feature_qualifier.py',ROOT/'tools/trainer_cheat_qualification.py',ROOT/'tools/weapon_audit.py',ROOT/'tests/test_weapon_audit.py'}
    inputs|={ROOT/'tools/sandbox_qualification.py',ROOT/'tools/spawn_qualification.py',ROOT/'tools/physics_impulse_qualification.py',ROOT/'tools/ped_physics_preparation_qualification.py',ROOT/'tests/test_physics_impulse_qualification.py'}
    inputs|={ROOT/'tools/ped_detach_qualification.py',ROOT/'tools/prop_activation_qualification.py',*physics_preparation_proof_tests()}
    inputs|={ROOT/'tools/player_transform_qualification.py',ROOT/'tools/vehicle_hop_qualification.py',ROOT/'tools/vehicle_controls_qualification.py',ROOT/'tests/test_player_transform_qualification.py',ROOT/'tests/test_vehicle_controls_qualification.py'}
    from native_binding_preparation import CONTRACT_FILES
    inputs|={ROOT/'tools'/name for name in CONTRACT_FILES}|{ROOT/'tools/native_binding_preparation.py'}
    source_unchanged=check()==head;passed=passed and source_unchanged
    receipt = {'utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),'passed':passed,'compile_jobs':args.jobs,'source_commit':head,'source_unchanged':source_unchanged,'scope':'CPU-only original trainer compilation and mocked native/transport tests; no game or GPU',
               'commands':rows,'sources':{str(p.relative_to(ROOT)):sha(p) for p in sorted(inputs)},
               'plugin':{'path':str(out/'project_mandy.asi'),'sha256':sha(out/'project_mandy.asi')} if passed else None}
    if (ROOT/'source-publication.json').is_file():
        from public_source import verify
        receipt['public_source']=verify(ROOT,pinned=False)
    (out/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({'passed':passed,'receipt':str(out/'receipt.json'),'plugin':receipt['plugin']}))
    return 0 if passed else 1

if __name__ == '__main__':
    raise SystemExit(main())
