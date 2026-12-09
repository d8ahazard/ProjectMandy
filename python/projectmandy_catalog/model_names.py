"""Installation model references; no model names or generated tables ship here."""
# SPDX-License-Identifier: GPL-3.0-or-later
# Model-key algorithm adapted from ScriptHook VI contributors' trainer_models.hpp,
# bfb9a3e3b48bc6299fcce8296d1768f9ef941de9. See NOTICE.txt.
from __future__ import annotations
import re
import xml.etree.ElementTree as ET

MASK=(1<<64)-1
def model_key(name):
    if not isinstance(name,str)or not re.fullmatch(r'[A-Za-z0-9_]{1,128}',name):
        raise ValueError('An exact installed ASCII model name is required')
    data=name.lower().encode('ascii');c1=0x87c37b91114253d5;c2=0x4cf5ad432745937f
    def rot(x,n):return ((x<<n)|(x>>(64-n)))&MASK
    def mix(x):
        x^=x>>33;x=x*0xff51afd7ed558ccd&MASK;x^=x>>33;x=x*0xc4ceb9fe1a85ec53&MASK
        return x^(x>>33)
    h1=h2=0;end=len(data)//16*16
    for at in range(0,end,16):
        k1=int.from_bytes(data[at:at+8],'little');k2=int.from_bytes(data[at+8:at+16],'little')
        h1^=rot(k1*c1&MASK,31)*c2&MASK;h1=(rot(h1,27)+h2)&MASK;h1=(h1*5+0x52dce729)&MASK
        h2^=rot(k2*c2&MASK,33)*c1&MASK;h2=(rot(h2,31)+h1)&MASK;h2=(h2*5+0x38495ab5)&MASK
    tail=data[end:]
    if len(tail)>8:h2^=rot(int.from_bytes(tail[8:],'little')*c2&MASK,33)*c1&MASK
    if tail:h1^=rot(int.from_bytes(tail[:8],'little')*c1&MASK,31)*c2&MASK
    h1^=len(data);h2^=len(data);h1=(h1+h2)&MASK;h2=(h2+h1)&MASK
    return (mix(h1)+mix(h2))&MASK

def xml_references(raw,source):
    """Read explicit model-name reference fields, never arbitrary word guesses."""
    if len(raw)>64<<20 or b'<!DOCTYPE' in raw.upper()or b'<!ENTITY' in raw.upper():
        raise ValueError('Model XML is oversized or contains external declarations')
    root=ET.fromstring(raw);out=[]
    for count,node in enumerate(root.iter()):
        if count>1_000_000:raise ValueError('Model XML exceeds its node bound')
        tag=str(node.tag).rsplit('}',1)[-1]
        if tag not in ('modelName','ModelName','vehicleModelName'):continue
        name=(node.text or '').strip()
        if not re.fullmatch(r'[A-Za-z0-9_]{1,128}',name):continue
        out.append(dict(model_key=f'0x{model_key(name):016X}',internal_name=name,
                        source=dict(source,root=root.tag,field=tag)))
    return out

def resolve_registered(references,registered,*,model_types=(5,)):
    """Join exact names to independently qualified registry kinds.

    The default remains vehicles. Callers must qualify any additional kind's
    predicate separately; a name never establishes player/animal eligibility.
    """
    kinds=frozenset(model_types)
    if not kinds or any(type(kind)is not int or not 0<=kind<=7 for kind in kinds):
        raise ValueError('Explicit observed model kinds are required')
    wanted={int(row['key'],0)for row in registered if row.get('model_type')in kinds}
    candidates={};sources={}
    for row in references:
        key=int(row['model_key'],0)
        if key!=model_key(row['internal_name']):raise ValueError('Installed model name does not match its full64 key')
        if key not in wanted:continue
        candidates.setdefault(key,set()).add(row['internal_name'].lower())
        sources.setdefault(key,[]).append(row['source'])
    names=[];unresolved=[]
    for key in sorted(wanted):
        found=candidates.get(key,set())
        if len(found)!=1:unresolved.append(dict(key=f'0x{key:016X}',reason='No exact installed model reference'if not found else'Conflicting exact installed names'));continue
        names.append(dict(key=f'0x{key:016X}',internal_name=next(iter(found)),sources=sources[key],
            label_basis='exact installed model-name reference and registered full64 key'))
    return dict(rows=names,unresolved=unresolved,registered_count=len(wanted))
