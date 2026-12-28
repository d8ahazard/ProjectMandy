from pathlib import Path
import struct
import sys
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.cached_text import collect


class Memory:
    def __init__(self):self.data={}
    def put(self,at,data):self.data.update({at+i:b for i,b in enumerate(data)})
    def read(self,at,size):return bytes(self.data.get(at+i,0)for i in range(size))


class CachedTextTests(unittest.TestCase):
    def fixture(self):
        m=Memory();title=0x100000;header=bytearray(0x60)
        struct.pack_into('<Q',header,0,0x20000);struct.pack_into('<IIQ',header,0x18,1,1,0x21000)
        m.put(title+0xab44480,header);m.put(0x21000,struct.pack('<Q',1))
        pool=bytearray(0x68);struct.pack_into('<QIII',pool,0x38,0x22000,8,1,0);struct.pack_into('<Q',pool,0x60,0x23000)
        m.put(title+0xab44380,pool);m.put(0x23000,b'\x01');m.put(0x20000,struct.pack('<Q',0x24000))
        bank=bytearray(16);struct.pack_into('<IQ',bank,4,1,0x25000);m.put(0x24000,bank)
        m.put(0x25000,struct.pack('<II',0,0));m.put(0x22000,struct.pack('<Q',0x26000));m.put(0x26000,struct.pack('<Q',0x27000))
        m.put(0x27000,struct.pack('<IIQ',1,0,0x28000));block=bytearray(272);block[:16]=b'\x80'*16
        key=0x12345;block[0]=key&127;struct.pack_into('<IIQ',block,16,key,0,0x29000);m.put(0x28000,block)
        node=bytearray(48);struct.pack_into('<QQ',node,0,0x2a000,0x2b000);m.put(0x29000,node)
        m.put(0x2a000,struct.pack('<QQQ',0,title+0x3756770,0));m.put(0x2b000,b'Invented text\0')
        return m,title

    def test_typed_controls_have_no_process_authority(self):
        memory,title=self.fixture();value=collect(memory,title)
        self.assertEqual(value['controls'],[dict(key='0x00012345',text='Invented text')])
        self.assertNotIn('address',str(value));self.assertNotIn('node',str(value))

    def test_wrong_text_node_type_is_not_read_as_a_label(self):
        memory,title=self.fixture();memory.put(0x2a008,struct.pack('<Q',title+123))
        self.assertEqual(collect(memory,title)['controls'],[])

    def test_stability_and_bounds_are_required(self):
        memory,title=self.fixture();original=memory.read;calls={}
        def changing(at,size):
            calls[(at,size)]=calls.get((at,size),0)+1
            raw=original(at,size)
            return bytes([raw[0]^1])+raw[1:]if at==0x29000 and calls[(at,size)]>1 else raw
        with self.assertRaisesRegex(ValueError,'changed'):collect(changing,title)
        with self.assertRaises(ValueError):collect(memory,title,limit=1000)

    def banks(self,banks):
        """Cached banks oldest first; each bank lists its layers of {key: text}."""
        m=Memory();title=0x100000;cursor=[0x30000]
        def alloc(data):
            at=cursor[0];m.put(at,data);cursor[0]+=(len(data)+0xff)&~0xff;return at
        resources=[]
        def layer(entries):
            block=bytearray(272);block[:16]=b'\x80'*16
            for slot,(key,text) in enumerate(entries.items()):
                vtable=alloc(struct.pack('<QQQ',0,title+0x3756770,0))
                node=alloc(struct.pack('<QQ',vtable,alloc(text.encode()+b'\0'))+bytes(32))
                block[slot]=key&127;struct.pack_into('<IIQ',block,16+slot*16,key,0,node)
            resources.append(alloc(struct.pack('<Q',alloc(struct.pack('<IIQ',1,0,alloc(bytes(block)))))))
            return len(resources)-1
        refs=[[layer(entries)for entries in layers]for layers in banks]
        slots=alloc(b''.join(struct.pack('<Q',r)for r in resources))
        bitmap=alloc(bytes([0xff])*8)
        array=alloc(b''.join(struct.pack('<Q',alloc(struct.pack('<IIQ',0,len(ids),alloc(b''.join(struct.pack('<II',0,i)for i in ids)))))for ids in refs))
        header=bytearray(0x60);struct.pack_into('<Q',header,0,array)
        struct.pack_into('<IIQ',header,0x18,len(banks),len(banks),alloc(b''.join(struct.pack('<Q',(i<<32)|1)for i in range(len(banks)))))
        m.put(title+0xab44480,header)
        pool=bytearray(0x68);struct.pack_into('<QIII',pool,0x38,slots,8,len(resources),0);struct.pack_into('<Q',pool,0x60,bitmap)
        m.put(title+0xab44380,pool)
        return m,title

    def test_every_cached_bank_contributes_base_layer_controls(self):
        newest={0x1000+i:f'Recent {i}'for i in range(8)}
        memory,title=self.banks([[{0x2001:'Installed A',0x2002:'Installed B'}],[newest]])
        keys={row['key']for row in collect(memory,title,limit=4)['controls']}
        self.assertEqual(len(keys),4);self.assertTrue({'0x00002001','0x00002002'}<=keys)

    def test_base_keys_overridden_by_a_later_layer_are_not_controls(self):
        memory,title=self.banks([[{0x3001:'Installed',0x3002:'Original'},{0x3002:'Patched',0x3003:'Added'}]])
        self.assertEqual(collect(memory,title)['controls'],[dict(key='0x00003001',text='Installed')])


if __name__=='__main__':unittest.main()
