"""Invented byte fixtures only; no original game bytes or live calls."""
import hashlib
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import candidate_pair_qualification as q


class PairQualification(unittest.TestCase):
    def fixture(self):
        data = b'invented precise temporary-pair contract'
        spans = (('SET_ENTITY_NO_COLLISION_ENTITY', 0x180, 5, len(data), hashlib.sha256(data).hexdigest()),)
        table = {'natives': {'SET_ENTITY_NO_COLLISION_ENTITY': {'rva': '0x180', 'args': 5}}}
        class Reader:
            def __init__(self): self.data = data; self.reads = 0; self.unstable = False
            def read(self, at, size):
                if (at, size) != (0x10180, len(data)): raise ValueError('Unexpected invented read')
                self.reads += 1
                return b'!' * size if self.unstable and self.reads > 1 else self.data
        return Reader(), table, spans

    def test_exact_binding_and_stable_contract(self):
        reader, table, spans = self.fixture()
        with patch.object(q, 'SPANS', spans):
            self.assertEqual(q.verify(reader, 0x10000, table), ['SET_ENTITY_NO_COLLISION_ENTITY'])
        self.assertEqual(reader.reads, 2)

    def test_wrong_arity_cannot_claim_temporary_pair(self):
        reader, table, spans = self.fixture(); table['natives']['SET_ENTITY_NO_COLLISION_ENTITY']['args'] = 4
        with patch.object(q, 'SPANS', spans), self.assertRaisesRegex(ValueError, 'binding differs'):
            q.verify(reader, 0x10000, table)

    def test_changed_or_unstable_contract_refused(self):
        for unstable in (False, True):
            reader, table, spans = self.fixture()
            if unstable: reader.unstable = True
            else: reader.data = b'!' * len(reader.data)
            with patch.object(q, 'SPANS', spans), self.assertRaisesRegex(ValueError, 'differs or changed'):
                q.verify(reader, 0x10000, table)


if __name__ == '__main__': unittest.main()
