"""Source integration regression for the short native melee diagnostic window.

No game invocation; the actual owner-loop deadline is evaluated against an
older loop clock to reproduce the callback ordering that lost the context.
"""
from pathlib import Path
import re
import unittest

SOURCE = (Path(__file__).resolve().parents[1] / "src/trainer/plugin.cpp").read_text()

class NativeProbeCadence(unittest.TestCase):
    def test_next_owner_iteration_does_not_add_a_delay(self):
        handler = SOURCE.split('if(action=="activate"&&(value=="tests.animal.native_attack"', 1)[1].split('if(diagnostic_camera_wake', 1)[0]
        expression = re.search(r'animal_input_probe_after=([^;]+);', handler).group(1)
        # The source expression is deliberately restricted; no C++ is executed.
        self.assertEqual(expression, '0')
        deadline = int(expression)
        for sampled_loop_now in (0, 100, 999):
            self.assertGreaterEqual(sampled_loop_now, deadline)
        self.assertIn('animal_combat->active()', handler)
        self.assertIn('IS_PED_IN_MELEE_COMBAT', handler)

    def test_exact_registered_private_routes_keep_the_existing_guard(self):
        handler = SOURCE.split('if(action=="activate"&&(value=="tests.animal.native_attack"', 1)[1].split('if(diagnostic_camera_wake', 1)[0]
        for action,control in (("tests.animal.native_fire","INPUT_MELEE_FIRE"),("tests.animal.native_hold_on","INPUT_MELEE_ATTACK_HOLD_ON")):
            self.assertIn(action,handler)
            self.assertIn(control,handler)
        for guard in ('diagnostic_action_lease.enabled()', 'animal_combat->active()', 'animal_attack->active()', 'sandbox_same(actor,animal_combat->status().actor)', 'IS_PED_IN_MELEE_COMBAT'):
            self.assertIn(guard,handler)

    def test_dispatch_is_once_and_requalifies_the_captured_context(self):
        dispatch = SOURCE.split('if(animal_input_probe&&now>=animal_input_probe_after){', 1)[1].split('animal_attack->advance(now,attack_allowed)', 1)[0]
        self.assertLess(dispatch.index('animal_input_probe=0;'), dispatch.index('animal_attack->begin('))
        for guard in ('attack_allowed', 'sandbox_same(actor,animal_input_probe_actor)', 'animal_input_probe_model', 'animal_combat->active()', 'IS_PED_IN_MELEE_COMBAT'):
            self.assertIn(guard, dispatch)
        self.assertEqual(dispatch.count('animal_attack->begin('), 1)
        self.assertIn('will not be repeated', dispatch)

class OwnedSpawnDiagnostic(unittest.TestCase):
 def test_private_handler_uses_only_the_completed_spawner_result(self):
  h=SOURCE.split('if(action=="activate"&&value=="tests.animal.attack_spawned"){',1)[1].split('if(action=="activate"&&(value=="tests.animal.native_attack"',1)[0]
  for x in ['diagnostic_action_lease.enabled()', 'animal_combat->eligible()', 'animal_attack->active()', 'sandbox_spawner->result()', 'inspect(result.entity)', 'diagnostic_spawned_combat_blocker(*target,result.correlation)', 'queue_animal_combat_intent(GetTickCount64(),250)']:
   self.assertIn(x,h)
  self.assertNotIn('q.get(',h)
  self.assertNotIn('TASK_MELEE',h)
 def test_preflight_and_dispatch_recheck_identity_and_protection(self):
  b=SOURCE.split('std::string diagnostic_spawned_combat_blocker(',1)[1].split('bool diagnostic_camera_motion_idle',1)[0]
  for x in ['result.ok','result.pending','result.resources_released','result.entity_quarantined','result.correlation!=correlation','sandbox_same(result.entity,expected.entity)','sandbox_owned_entities.contains','expected.process!=sandbox_process_token','fresh->model!=expected.model','sandbox_same(fresh->entity,actor->entity)','sandbox_distance(fresh->position,actor->position)>144.f','story_power_protection->block_reason(*fresh)','IS_ENTITY_A_PED','IS_PED_A_PLAYER','NETWORK_GET_ENTITY_IS_NETWORKED','GET_ENTITY_HEALTH']:
   self.assertIn(x,b)
 def test_dispatch_consumes_captured_intent_before_existing_controller(self):
  d=SOURCE.split('}else if(animal_combat_spawned_target){',1)[1].split('}else if(const auto view=',1)[0]
  self.assertLess(d.index('animal_combat_intent=false'),d.index('animal_combat->begin(target,now)'))
  self.assertLess(d.index('animal_combat_spawned_target.reset()'),d.index('animal_combat->begin(target,now)'))
  self.assertEqual(d.count('animal_combat->begin('),1)
  self.assertIn('diagnostic_spawned_combat_blocker(target,correlation)',d)
  self.assertNotIn('SET_ENTITY_HEALTH',d)

class NativeMeleeOwnership(unittest.TestCase):
    def test_ordinary_x_cannot_dispatch_ai_charge(self):
        loop=SOURCE.split('const bool key=animal_key_input.edge',1)[1].split('if(animal_input_probe&&',1)[0]
        self.assertNotIn('engine_hash("INPUT_FRONTEND_X")',loop)
        self.assertNotIn('charge_pressed',loop)
        self.assertIn('if((key||pad)&&attack_foreground&&attack_allowed)',loop)
        self.assertIn('queue_animal_charge(now)',loop)

if __name__ == '__main__': unittest.main()
