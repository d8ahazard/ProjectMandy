"""Integration invariants around the separately owned outgoing appearance source."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
class ReplacementSourceLifecycle(unittest.TestCase):
 def test_outgoing_source_survives_recipe_and_recovery(self):
  s=(ROOT/'src/trainer/plugin.cpp').read_text(encoding='utf-8')
  start=s.index('const bool recipe_done=')
  end=s.index('if(prior_mandy!=mandy_clothes_message)',start)
  block=s[start:end]
  self.assertIn('!composition_controller->lease_held()',block)
  self.assertIn('!composition_controller->recovery_pending()',block)
  self.assertLess(block.index('if(recipe_done&&!outgoing_done)'),block.index('replacement_reacquisition->release(now)'))
  self.assertIn('if(recipe_done&&outgoing_done)',block)
 def test_previous_verified_source_not_pending_source_binds_reacquisition(self):
  s=(ROOT/'src/trainer/plugin.cpp').read_text(encoding='utf-8')
  self.assertEqual(s.count('begin(selected_replacement,replacement_verified_source_parts,GetTickCount64(),confirmed_salon_hair)'),2)
  self.assertIn('f.source->begin(selected_replacement,replacement_verified_source_parts,now,confirmed_salon_hair)',s)
  self.assertIn('if(mandy_clothes_verified){const bool had_previous=!replacement_verified_source_parts.empty();confirmed_salon_hair.reset();replacement_verified_source_parts=replacement_source_parts;',s)
  self.assertIn('capture_owned_sources();},[]{return composition_port->capture();}',s)
 def test_suit_transfer_is_actor_bound_and_separate_from_restore_action(self):
  s=(ROOT/'src/trainer/plugin.cpp').read_text(encoding='utf-8')
  self.assertNotIn('replacement.restoreoutfit',s)
  self.assertIn('same_exact_source_snapshot(*current,*suit.worn)',s)
  self.assertIn('same_exact_source_snapshot(*original,*live)',s)
  self.assertIn('suit.original->verified()',s)
  self.assertIn('keep_intent_epoch==user_intent_epoch&&mandy_clothes_verified',s)
  self.assertIn('costume_backend.assets.reset()',s)
 def test_authority_keeps_strict_capture_and_registration(self):
  s=(ROOT/'src/trainer/composition_port.hpp').read_text(encoding='utf-8')
  prepare=s[s.index('CompositionBackend backend()'):]
  self.assertIn('const auto current=capture();',prepare)
  planner=(ROOT/'src/trainer/replacement_composition.hpp').read_text(encoding='utf-8')
  self.assertIn('if(!part.registered||!part.source_provenance)',planner)
 def test_status_uses_live_descriptor_and_cleanup_invalidates_stale_authority(self):
  s=(ROOT/'src/trainer/plugin.cpp').read_text(encoding='utf-8')
  self.assertIn('composition_assets->source_descriptor().low',s)
  self.assertIn('"held",composition_assets&&composition_assets->held()',s)
  assets=(ROOT/'src/trainer/composition_assets.hpp').read_text(encoding='utf-8')
  self.assertIn('if(released){descriptor_=candidate_={};last_status_=0;',assets)
if __name__=='__main__':unittest.main()
