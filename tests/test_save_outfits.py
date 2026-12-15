from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from projectmandy_save import codec, outfits, worker
from test_save_codec import jsav

SLOTS = sorted(set(outfits.OUTFIT_SLOTS) | {0x1116fccb + i for i in range(outfits.SLOT_COUNT - len(outfits.OUTFIT_SLOTS))})


def entry(who, filled=(), active=0x9d26590d):
    records = []
    for slot in SLOTS:
        kits, label = filled.get(slot, ((), 0)) if isinstance(filled, dict) else ((), 0)
        records.append(outfits.record_text(slot, kits, label))
    return (b'{"$key":"0x%08x","$0x05d6ce7c":[' % outfits.ENTRIES[who] + b','.join(records) +
            b'],"$0x6a7e136d":{"$data":"0x%08x"},"$0x8272bc03":{"$data":"0x%08x"}}' % (active, active))


def section(jason=None, active=0x9d26590d):
    return (b'{"$key":"0x9653b39d","$0x1":1,"$0x32fe6867":[' + entry('jason', jason or {}, active) + b',' +
            entry('lucia') + b'],"$0x2":[1,2]}')


def document(appearance):
    return codec.parse_jsav(jsav([b'{"a":1}', appearance, b'{"b":[3,4]}'], [1, 0x9653b39d, 3]))


class SavedOutfitTests(unittest.TestCase):
    def test_costume_party_goes_into_the_first_free_listed_slot(self):
        before = document(section())
        body, change = outfits.add_preset(before, 'costume_party')
        after = codec.parse_jsav(body)
        records, _ = outfits.read_entry(after.blocks[1].raw, 'jason')
        self.assertEqual(change['slot'], '%08x' % outfits.OUTFIT_SLOTS[0])
        self.assertEqual(records[outfits.OUTFIT_SLOTS[0]]['kits'], outfits.PRESETS['costume_party']['kits'])
        self.assertEqual(records[outfits.OUTFIT_SLOTS[0]]['label'], 0xd8f4b594)
        self.assertEqual([b.raw for b in after.blocks[::2]], [b.raw for b in before.blocks[::2]])
        lucia = b'{"$key":"0x%08x"' % outfits.ENTRIES['lucia']
        self.assertEqual(after.blocks[1].raw.split(lucia)[1], before.blocks[1].raw.split(lucia)[1])
        again, change = outfits.add_preset(after, 'costume_party')
        self.assertTrue(change['already_present'])
        self.assertEqual(again, body)

    def test_colossus_goes_to_lucia_only(self):
        before = document(section())
        body, change = outfits.add_preset(before, 'colossus')
        after = codec.parse_jsav(body)
        self.assertEqual(change['character'], 'lucia')
        lucia, _ = outfits.read_entry(after.blocks[1].raw, 'lucia')
        self.assertEqual(lucia[outfits.OUTFIT_SLOTS[0]]['label'], 0x7ef06adb)
        self.assertEqual(outfits.read_entry(after.blocks[1].raw, 'jason')[0], outfits.read_entry(before.blocks[1].raw, 'jason')[0])

    def test_hidden_worn_and_player_saved_slots_are_skipped(self):
        first, second, third = outfits.OUTFIT_SLOTS[:3]
        taken = {first: ((), outfits.PLAYER_SAVED_LABEL)}
        _, change = outfits.add_preset(document(section(taken, active=second)), 'costume_party')
        self.assertEqual(change['slot'], '%08x' % third)
        taken = {s: (((0x1, outfits.BASE),), 0xcbe62f7c) for s in outfits.OUTFIT_SLOTS if s != outfits.HIDDEN}
        with self.assertRaisesRegex(codec.SaveError, 'already has 10'):
            outfits.add_preset(document(section(taken)), 'costume_party')

    def test_unfamiliar_layout_is_refused(self):
        broken = section().replace(b'"$0xd690d968":0}', b'"$0xd690d968":0,"x":1}', 1)
        with self.assertRaisesRegex(codec.SaveError, 'nothing changed'):
            outfits.add_preset(document(broken), 'costume_party')
        with self.assertRaises(codec.SaveError):
            outfits.add_preset(document(section()), 'not_a_preset')

    def test_worker_stages_a_new_copy(self):
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / 'in' / 'save.jsav'
            source.parent.mkdir()
            source.write_bytes(document(section()).raw)
            reply = worker.dispatch({'id': '1', 'op': 'edit_add_outfit', 'input': str(source), 'preset': 'costume_party',
                                     'output_dir': str(Path(folder) / 'out')})
            self.assertTrue(reply['ok'], reply['error'])
            self.assertIn('Costume Party added', reply['result']['summary_lines'][0])
            staged = codec.read_save(reply['result']['input_for_reload'])
            self.assertEqual(outfits.read_entry(staged.document.blocks[1].raw, 'jason')[0][outfits.OUTFIT_SLOTS[0]]['label'], 0xd8f4b594)
            self.assertEqual(source.read_bytes(), document(section()).raw)


if __name__ == '__main__':
    unittest.main()
