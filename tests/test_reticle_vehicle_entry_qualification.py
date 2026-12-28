"""Synthetic guard tests; no recovered instruction fixtures or game process."""
import sys
import unittest
from pathlib import Path
from unittest.mock import patch
from hashlib import sha256

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import reticle_vehicle_entry_qualification as q


class QualificationTests(unittest.TestCase):
    def proof(self, cells=3, raw=b'original-synthetic-body'):
        return ('IS_VEHICLE_SEAT_FREE', 0x100, cells, len(raw), sha256(raw).hexdigest())

    def test_exact_three_cell_binding(self):
        raw=b'original-synthetic-body'
        class Reader:
            def read(self, address, size):
                self_address = address
                if self_address != 0x1100:
                    raise AssertionError('Only the declared bounded span may be read')
                return raw[:size]
        table={'natives': {'IS_VEHICLE_SEAT_FREE': {'rva': '0x100', 'args': 3}}}
        with patch.object(q, 'SPANS', (self.proof(),)):
            self.assertEqual(q.verify(Reader(), 0x1000, table), ['IS_VEHICLE_SEAT_FREE'])
            table['natives']['IS_VEHICLE_SEAT_FREE']['args']=4
            with self.assertRaisesRegex(ValueError, 'binding differs'):
                q.verify(Reader(), 0x1000, table)

    def test_changed_bytes_are_not_qualified(self):
        class Reader:
            def read(self, address, size):return b'x' * size
        table={'natives': {'IS_VEHICLE_SEAT_FREE': {'rva': 0x100, 'args': 3}}}
        with patch.object(q, 'SPANS', (self.proof(),)):
            with self.assertRaisesRegex(ValueError, 'body differs'):
                q.verify(Reader(), 0x1000, table)

    def test_unstable_reread_is_refused(self):
        raw=b'original-synthetic-body'
        class Reader:
            reads=0
            def read(self, address, size):
                self.reads+=1
                return raw if self.reads==1 else b'x' * size
        table={'natives': {'IS_VEHICLE_SEAT_FREE': {'rva': 0x100, 'args': 3}}}
        with patch.object(q, 'SPANS', (self.proof(),)):
            with self.assertRaisesRegex(ValueError, 'body changed'):
                q.verify(Reader(), 0x1000, table)

    def test_shipped_guard_declares_actual_cell_counts(self):
        shapes={name:cells for name,_,cells,_,_ in q.SPANS if cells is not None}
        self.assertEqual(shapes['IS_VEHICLE_SEAT_FREE'], 3)
        self.assertEqual(shapes['GET_PED_IN_VEHICLE_SEAT'], 3)
        self.assertEqual(shapes['SET_PED_INTO_VEHICLE'], 5)


if __name__ == '__main__':unittest.main()
