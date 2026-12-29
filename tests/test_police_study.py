"""Synthetic observations only. No process handles or installed game needed."""
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import police_study as study
import qualify_features
import sandbox_qualification


def sample(tick, aim=True, partial=False):
    def actor(key):
        return dict(id=key, model='3', xyz=[1, 2, 3], mission=False, vehicle=None,
                    awareness_signal=False, shooting_signal=False,
                    aim_candidates=[], incident_raw=-1, pursuers_raw=0)
    player, officer, shooter = map(actor, ('1:1', '2:1', '3:1'))
    player['incident_raw'] = 42
    officer['aim_candidates'] = ['3:1'] if aim else ['1:1']
    shooter['shooting_signal'] = True
    shooter['vehicle'] = dict(id='5:3', driver='3:1', mission=False)
    return dict(schema=1, tick_ms=tick, player='1:1', wanted=2, partial=partial,
                actors=[player, officer, shooter])


class PoliceStudyTests(unittest.TestCase):
    def test_heat_is_separate_from_actor_attribution(self):
        raw = dict(scanning=False, level=3, serial="1", outcome=7, officer="unused")
        self.assertEqual(study.heat_context(raw), dict(level=3, serial="1", outcome=7))
        self.assertIsNone(study.heat_context(dict(raw, scanning=True)))
        self.assertIsNone(study.heat_context(dict(raw, outcome=6)))
        self.assertIsNone(study.heat_context(dict(raw, level=0))["level"])

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / 'observations.jsonl'
        self.state = dict(pid=55, identity={'created': 678}, mode='play',
                          native_environment={'PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE': '1'})
        root = patch('pm_runtime.PRIVATE', self.path.parent)
        root.start()
        self.addCleanup(root.stop)

    def write_fixture(self, *samples):
        records = [dict(version=1, scene='quiet', planned=len(samples))]
        records += [dict(request=str(i), sample=s) for i, s in enumerate(samples)]
        self.path.write_text(''.join(json.dumps(r)+'\n' for r in records), encoding='utf-8')

    def test_witness_only_uses_fresh_private_distinct_roles(self):
        state = dict(mode='play', native_environment={'PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE': '1'})
        with patch.object(study.menu, 'call') as dispatch:
            with self.assertRaises(ValueError):
                study.witness({}, '2:1', '3:1')
            with self.assertRaises(ValueError):
                study.witness(state, '2:1', '2:1')
            dispatch.assert_not_called()
            dispatch.return_value = dict(ok=True, completed=True, result=dict(police_observation=sample(1)))
            with self.assertRaises(ValueError):
                study.witness(state, '2:1', '1:1')
            self.assertEqual(dispatch.call_count, 1)
            study.witness(state, '2:1', '3:1')
            self.assertEqual(dispatch.call_count, 3)
            self.assertEqual(dispatch.call_args.args[2], 'tests.police.witness.2:1.3:1')

    def test_role_analysis(self):
        self.write_fixture(sample(200), sample(400, partial=True), sample(600, aim=False))
        info = study.report(self.path, '2:1', '3:1')
        self.assertEqual(info['labeled_pair']['longest_consecutive_aim'], 2)
        self.assertEqual(info['labeled_pair']['aim_at_player'], 1)
        self.assertEqual(info['actors']['3:1']['driver'], 3)
        self.assertEqual(info['actors']['3:1']['incidents'], [-1])
        self.assertEqual(info['partial_samples'], 1)
        self.assertEqual(info['wanted'], [{'tick_ms': 200, 'value': 2}])
        self.assertIsNone(study.report(self.path)['labeled_pair'])
        with self.assertRaises(ValueError):
            study.report(self.path, '1:1', '2:1')
        with self.assertRaises(ValueError):
            study.report(self.path, '2:1', '3:2')

    def test_identity_and_cadence(self):
        self.write_fixture(sample(500), sample(500))
        with self.assertRaises(ValueError):
            study.report(self.path)
        changed = sample(600)
        changed['actors'][0]['model'] = '4'
        self.write_fixture(sample(500), changed)
        with self.assertRaises(ValueError):
            study.report(self.path)
        stale = sample(700)
        stale['actors'][1]['aim_candidates'] = ['3:2']
        with self.assertRaises(ValueError):
            study.validate(stale)

    def test_private_single_submission(self):
        def respond(state, action, value, **kwargs):
            self.assertIs(state, self.state)
            self.assertEqual((action, value), ('activate','tests.police.observe'))
            return dict(id=kwargs['request_id'], ok=True, pending=False, completed=True,
                        result=dict(police_observation=sample(1000)))
        with patch.object(study.menu, 'call', side_effect=respond) as call:
            study.capture(self.state, 'quiet', self.path, 1, .25)
            self.assertTrue(study.report(self.path)['complete'])
            with self.assertRaises(ValueError):
                study.capture(self.state, 'quiet', self.path, 1, .25)
            self.state['native_environment']['PROJECTMANDY_PUBLIC_RELEASE'] = '1'
            with self.assertRaises(ValueError):
                study.capture(self.state, 'quiet', self.path.with_suffix('.other'), 1, .25)
            self.assertEqual(call.call_count, 1)

    def test_timeout_not_retried(self):
        with patch.object(study.menu, 'call', return_value={'pending': True}) as call:
            with self.assertRaises(ValueError):
                study.capture(self.state, 'quiet', self.path, 10, .25)
            self.assertEqual(call.call_count, 1)
            self.assertFalse(study.report(self.path)['complete'])
            self.assertTrue(study.report(self.path)['errors'])

    def test_contact_edges_need_continuity_and_one_direction(self):
        def sample(t, hit=False, back=False, model='adult', aim='p'):
            return dict(tick_ms=t, player='p', actors=[dict(id='p', model='lead', melee_target='n'),
                        dict(id='n', model=model, melee_target=aim, damage_to_player=hit, damage_from_player=back)])
        old = sample(0)
        hit = sample(300, True)
        self.assertEqual(study.contact_edges([old, hit, hit]), [dict(tick_ms=300, source='n', target='p')])
        self.assertEqual(study.contact_edges([old, sample(200, back=True)])[0]['source'], 'p')
        for bad in ([hit], [old, None, hit], [hit, sample(600, True)], [old, sample(2000, True)],
                    [old, sample(300, True, True)], [old, sample(300, True, model='changed')],
                    [sample(0, aim=None), sample(300, True, aim=None)]):
            self.assertEqual(study.contact_edges(bad), [])

    def test_responder_identity_proof(self):
        spans = qualify_features.power_crime_qualification.RESPONDER_GROUP
        source = (ROOT / 'src/trainer/feature_qualification.hpp').read_text(encoding='utf-8')
        names = re.findall(r'"([^"]+)"', source.split('"responder_group_spans",{')[1].split('});')[0])
        self.assertEqual(names, [row[0] for row in spans])
        self.assertEqual([(n, c) for n, _, c, _, _ in spans if c is not None],
                         [('GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH', 2)])
        self.assertLess(sum(s[3] for s in spans)*2, 65536)
        with self.assertRaises(ValueError):
            sandbox_qualification.verify(None, 1, {'natives': {}}, spans)

    def test_conflict_reads(self):
        spans = qualify_features.power_crime_qualification.CONFLICT_READS
        source = (ROOT / 'src/trainer/feature_qualification.hpp').read_text(encoding='utf-8')
        names = re.findall(r'"([^"]+)"', source.split('"conflict_reads_spans",{')[1].split('});')[0])
        self.assertEqual(names, [row[0] for row in spans])
        self.assertEqual(len(names), 51)
        self.assertIn("REGISTER_HATED_TARGETS_AROUND_PED", names)
        self.assertIn("TASK_COMBAT_HATED_TARGETS", names)
        self.assertNotIn("SET_RELATIONSHIP_BETWEEN_GROUPS", names)
        self.assertIn("SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH", names)
        self.assertNotIn("_SET_PED_LAW_BEHAVIOUR", names)

    def test_incident_proof(self):
        group = qualify_features.power_crime_qualification.INCIDENT_REPORT
        source = (ROOT / 'src/trainer/feature_qualification.hpp').read_text(encoding='utf-8')
        names = re.findall(r'"([^"]+)"', source.split('"incident_report_spans",{')[1].split('});')[0])
        self.assertEqual(names, [row[0] for row in group])
        self.assertEqual({n: a for n, _, a, _, _ in group if a is not None},
                         {'GET_WANTED_LEVEL_THRESHOLD': 1, 'REPORT_CRIME': 1})
        self.assertLess(sum(r[3] for r in group)*2, 65536)

    def test_transfer_uses_independent_read_only_proof(self):
        source = (ROOT / 'src/trainer/feature_qualification.hpp').read_text(encoding='utf-8')
        names = re.findall(r'"([^"]+)"', source.split('"heat_transfer_reads_spans",{')[1].split('});')[0])
        self.assertEqual(names, [r[0] for r in qualify_features.TRANSFER_READS])
        self.assertTrue(set(qualify_features.TRANSFER_READS) < set(qualify_features.POLICE_READS))
        self.assertNotIn("IS_PED_SHOOTING", names)

    def test_proof_manifest_matches_cpp(self):
        group = qualify_features.POLICE_READS
        source = (ROOT / 'src/trainer/feature_qualification.hpp').read_text(encoding='utf-8')
        names = re.findall(r'"([^"]+)"', source.split('"police_observation_spans",{')[1].split('});')[0])
        self.assertEqual(names, [r[0] for r in group])
        self.assertEqual(len(set(names)), len(names))
        self.assertFalse(any(n.startswith(('SET_', 'TASK_', 'CLEAR_', 'REPORT_', 'VI_RAISE_')) for n in names))
        self.assertNotIn('GET_CURRENT_TARGET_FOR_PED', names)
        self.assertNotIn('_0xCC532654BF7AE433', names)
        self.assertLess(len(group)*2, 128)
        self.assertLess(sum(r[3] for r in group)*2, 65536)
        with self.assertRaises(ValueError):
            sandbox_qualification.verify(None, 1, {'natives': {}}, group)


if __name__ == '__main__':
    unittest.main()
