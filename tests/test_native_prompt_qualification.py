"""Authored capability receipts only; no extracted text or process fixtures."""
import copy
import hashlib
import sys
from pathlib import Path
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from native_prompt_qualification import validate_marker, LABEL_KEYS
import native_prompt_qualification as qualification
import sandbox_qualification


def fixture():
    return dict(schema='ProjectMandy.NativePromptLabels', version=1, pid=42,
                creation_filetime=123456789012345678, text_lookup_arity=4,
                label_version=5, text_copy_version=1, labels=list(LABEL_KEYS))


class PromptQualificationTests(unittest.TestCase):
    def test_contextual_contract_requires_exact_three_cell_setter_and_full_path(self):
        names={name:cells for name,_,cells,_,_ in qualification.CONTEXTUAL_SPANS}
        self.assertEqual(qualification.CONTEXTUAL_ATTRIBUTE,37)
        self.assertEqual(names['_UI_PROMPT_SET_ATTRIBUTE'],3)
        self.assertEqual(set(names),{'_UI_PROMPT_SET_ATTRIBUTE','prompt-attribute-dispatch',
            'prompt-attribute-bit-operation','prompt-contextual-selection',
            'prompt-arbitration-selection','prompt-arbitration-reason'})
        self.assertTrue(set(qualification.CONTEXTUAL_SPANS).issubset(qualification.SPANS))

    def test_contextual_binding_and_every_internal_span_are_fail_closed(self):
        # Invented bytes exercise the production verifier. No title bytes ship.
        data={0x1100:b'authored setter fixture',0x1200:b'authored selection fixture'}
        spans=tuple((name,rva,cells,len(data[0x1000+rva]),hashlib.sha256(data[0x1000+rva]).hexdigest())
                    for name,rva,cells in [('_UI_PROMPT_SET_ATTRIBUTE',0x100,3),('prompt-contextual-selection',0x200,None)])
        class Reader:
            def read(self,address,size):return data[address][:size]
        table={'natives':{'_UI_PROMPT_SET_ATTRIBUTE':{'rva':'0x100','args':3}}}
        self.assertEqual(sandbox_qualification.verify(Reader(),0x1000,table,spans),[x[0]for x in spans])
        for bad in ({'rva':'0x100','args':2},{'rva':'0x101','args':3},{}):
            with self.assertRaisesRegex(ValueError,'binding differs'):
                sandbox_qualification.verify(Reader(),0x1000,{'natives':{'_UI_PROMPT_SET_ATTRIBUTE':bad}},spans)
        for address in tuple(data):
            original=data[address];data[address]=b'X'+original[1:]
            with self.assertRaisesRegex(ValueError,'differs or changed'):
                sandbox_qualification.verify(Reader(),0x1000,table,spans)
            data[address]=original

    def test_contextual_changed_between_reads_is_refused(self):
        raw=b'authored mutable fixture'
        span=('prompt-contextual-selection',0x100,None,len(raw),hashlib.sha256(raw).hexdigest())
        class Reader:
            calls=0
            def read(self,address,size):
                self.calls+=1
                return raw if self.calls==1 else b'X'*size
        with self.assertRaisesRegex(ValueError,'differs or changed'):
            sandbox_qualification.verify(Reader(),0x1000,{},(span,))

    def test_current_process(self):
        self.assertEqual(validate_marker(fixture(), 42, 123456789012345678)['label_keys'], list(LABEL_KEYS))

    def test_other_process_or_generation(self):
        for pid, stamp in [(43, 123456789012345678), (42, 123456789012345679)]:
            with self.assertRaises(ValueError):
                validate_marker(fixture(), pid, stamp)

    def test_exact_integer_identity(self):
        value = fixture();value['creation_filetime'] = float(value['creation_filetime'])
        with self.assertRaises(ValueError):
            validate_marker(value, 42, 123456789012345678)

    def test_old_abi(self):
        value = fixture();value['text_lookup_arity'] = 2
        with self.assertRaises(ValueError):
            validate_marker(value, 42, 123456789012345678)

    def test_old_label_version(self):
        for version in (1,2,3,4):
            value=fixture();value["label_version"]=version
            with self.assertRaises(ValueError):validate_marker(value,42,123456789012345678)

    def test_old_text_copy_contract(self):
        value=fixture();value.pop("text_copy_version")
        with self.assertRaises(ValueError):validate_marker(value,42,123456789012345678)

    def test_incomplete_labels(self):
        value = fixture();value['labels'][-1] = value['labels'][0]
        with self.assertRaises(ValueError):
            validate_marker(value, 42, 123456789012345678)

    def test_lightning_key_is_required(self):
        self.assertEqual(len(LABEL_KEYS),18)
        self.assertEqual(LABEL_KEYS[-1],0x71E00012)
        value=fixture();value["labels"].pop()
        with self.assertRaises(ValueError):validate_marker(value,42,123456789012345678)

    def test_booleans_are_not_schema_versions(self):
        value = fixture();value['version'] = True
        with self.assertRaises(ValueError):
            validate_marker(value, 42, 123456789012345678)


if __name__ == '__main__':
    unittest.main()
