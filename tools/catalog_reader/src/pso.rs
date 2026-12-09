//! PSO files (`PSIN` magic): the plain-file form of the self-describing
//! meta format of the `0x7a` resources (`meta7a.rs`).
//!
//! Two wire variants exist in retail archives (both start with `PSIN` and use
//! `magic (4) + u32 BE size (incl. header)` sections):
//! - **Little-endian `LSCH` PSO** (primary format, 17,557 retail files):
//!   - `PSIN`: instance data. Little-endian block table of N entries
//!     `{u32 struct hash (low 32 bits), u32 byte length, 8 x aa}` from +8,
//!     then the blocks, each 16-byte aligned, from the first aligned offset
//!     after the table. Pointers are pool references `(offset << 20) | block`
//!     (1-based block index).
//!   - `LSCH`: schema. Struct table of 32-byte entries `{u64 name hash, u32
//!     info (alignment/flags), u32 0, 8 x aa, u32 size, u16 0, u16 member
//!     count}`, then all members as 16-byte records in table order, the same
//!     record layout as the meta resources: `{u32 name (joaat, case-
//!     sensitive), u32 offset, u8 type, u8 sub, u16 reference, u32 extra}`.
//!     Struct references (`extra`) and block hashes use the low 32 bits of
//!     the 64-bit struct hash.
//!   - `LENM`: enum tables. 24-byte headers `{u64 enum hash, 8 x ee, u32 value
//!     count, u32 0}` followed by all values in header order as 16-byte entries
//!     `{i64 value, u32 name hash (case-sensitive joaat), u32 0}`.
//!   - `LSNS` (not decoded), `LGID`, `LRSC` (a copy of the meta resource
//!     header: `0DRPz`, at +0x10 u32 1-based root block index, at +0x38 u16
//!     struct count, u16 enum count, u16 block count), `CHKS`.
//! - **Big-endian `PMAP`/`PSCH` legacy PSO1** (62 retail files across
//!   `data.rpf`, `packs.rpf`, `anim.rpf`):
//!   - `PMAP`: `+0x00 u32 BE root_block` (1-based), `+0x08 u16 BE block_count`,
//!     `+0x10` `block_count` × 16-byte BE `{u32 hash, u32 offset, u32 0, u32 len}`
//!     pointing into `PSIN` (relative to the `PSIN` magic).
//!   - `PSCH`: `+0x00 u32 BE count`, `count` × 8-byte BE `{u32 hash, u32 off}`
//!     index into struct definitions (`kind=0`, 12 B header + 12 B BE members)
//!     and enum definitions (`kind=1`, 4 B header + 16 B BE `{u32 name_hash,
//!     u32 0, i64 value}` entries).
//!   - Pointers in `PSIN` are 8-byte hybrid pool references: `w0 = be32(p)`
//!     (`block = w0 & 0xfff`, `off_lo = w0 >> 20`), `w1 = le32(p + 4)`
//!     (`off = (w1 << 12) | off_lo`). `atString` (`0x0b`/`0x03`) supports
//!     inline SSO when byte `+15` has bit 7 set (`len = b15 & 0x7f`).

use crate::meta7a::{Member, Meta, StructDef};
use crate::resource::Resource;
use std::collections::HashMap;

/// One value in a PSO `LENM` enum definition.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct EnumValue {
    pub value: i64,
    /// Case-sensitive joaat hash of the enum value's identifier.
    pub name_hash: u32,
}

/// One enum table decoded from a PSO `LENM` section.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct EnumDef {
    pub hash64: u64,
    /// Low 32 bits of `hash64` (matches `Member::extra` in `LSCH`).
    pub hash: u32,
    pub values: Vec<EnumValue>,
}

pub struct Pso {
    pub res: Resource,
    pub structs: HashMap<u32, StructDef>,
    /// Full 64-bit struct hashes by their low 32 bits.
    pub struct64: HashMap<u32, u64>,
    /// Enum definitions from `LENM`, keyed by low 32 bits of the enum hash.
    pub enums: HashMap<u32, EnumDef>,
    pub blocks: Vec<(u32, u32, usize)>,
    /// 1-based root block, if the `LRSC` header copy is present.
    pub root: Option<usize>,
}

fn be32(d: &[u8], o: usize) -> Option<u32> {
    Some(u32::from_be_bytes(d.get(o..o + 4)?.try_into().ok()?))
}
fn be16(d: &[u8], o: usize) -> u16 {
    d.get(o..o + 2).map(|b| u16::from_be_bytes(b.try_into().unwrap())).unwrap_or(0)
}
fn be32_or0(d: &[u8], o: usize) -> u32 {
    d.get(o..o + 4).map(|b| u32::from_be_bytes(b.try_into().unwrap())).unwrap_or(0)
}
fn be64(d: &[u8], o: usize) -> u64 {
    d.get(o..o + 8).map(|b| u64::from_be_bytes(b.try_into().unwrap())).unwrap_or(0)
}
fn bef32(d: &[u8], o: usize) -> f32 {
    f32::from_bits(be32_or0(d, o))
}
fn le32(d: &[u8], o: usize) -> u32 {
    d.get(o..o + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap())).unwrap_or(0)
}
fn le16(d: &[u8], o: usize) -> u16 {
    d.get(o..o + 2).map(|b| u16::from_le_bytes(b.try_into().unwrap())).unwrap_or(0)
}
fn le64(d: &[u8], o: usize) -> u64 {
    d.get(o..o + 8).map(|b| u64::from_le_bytes(b.try_into().unwrap())).unwrap_or(0)
}

/// Section magic -> (data offset, data length).
pub fn sections(d: &[u8]) -> HashMap<[u8; 4], (usize, usize)> {
    let mut m = HashMap::new();
    let mut o = 0;
    while o + 8 <= d.len() {
        let Some(sz) = be32(d, o + 4).map(|x| x as usize) else { break };
        if sz < 8 || o + sz > d.len() {
            break;
        }
        m.insert(d[o..o + 4].try_into().unwrap(), (o + 8, sz - 8));
        o += sz;
    }
    m
}

pub fn is_pso(d: &[u8]) -> bool {
    d.starts_with(b"PSIN")
}

/// Parse the `LENM` section payload (after the 8-byte section header) into
/// enum definitions keyed by the low 32 bits of each 64-bit enum hash.
pub fn parse_lenm(e: &[u8]) -> HashMap<u32, EnumDef> {
    let mut hdrs = Vec::new();
    let mut k = 0;
    while k + 24 <= e.len() && e[k + 8..k + 16] == [0xee; 8] {
        let hash64 = le64(e, k);
        let count = le32(e, k + 16) as usize;
        hdrs.push((hash64, count));
        k += 24;
    }
    let mut enums = HashMap::with_capacity(hdrs.len());
    for (hash64, count) in hdrs {
        let mut values = Vec::with_capacity(count.min((e.len().saturating_sub(k)) / 16));
        for _ in 0..count {
            if k + 16 > e.len() {
                break;
            }
            let value = le64(e, k) as i64;
            let name_hash = le32(e, k + 8);
            values.push(EnumValue { value, name_hash });
            k += 16;
        }
        let hash = hash64 as u32;
        enums.insert(hash, EnumDef { hash64, hash, values });
    }
    enums
}

pub fn parse(d: &[u8]) -> Option<Pso> {
    let sec = sections(d);
    let &(pi, pl) = sec.get(b"PSIN")?;
    let &(si, sl) = sec.get(b"LSCH")?;
    let sys = d[pi - 8..pi + pl].to_vec();
    let s = &d[si..si + sl];
    // Schema.
    let mut ents = Vec::new();
    let mut k = 0;
    while k + 32 <= s.len() && s[k + 16..k + 24] == [0xaa; 8] {
        ents.push((le64(s, k), le32(s, k + 24), le16(s, k + 30) as usize));
        k += 32;
    }
    let mut structs = HashMap::new();
    let mut struct64 = HashMap::new();
    for (h, size, mc) in ents {
        let members = (0..mc)
            .map(|i| {
                let m = k + 16 * i;
                Member { hash: le32(s, m), off: le32(s, m + 4), ty: s.get(m + 8).copied().unwrap_or(0), sub: s.get(m + 9).copied().unwrap_or(0), reference: le16(s, m + 10), extra: le32(s, m + 12) }
            })
            .collect();
        k += 16 * mc;
        let h32 = h as u32;
        struct64.insert(h32, h);
        structs.insert(h32, StructDef { hash: h32, size, members });
    }
    let enums = sec.get(b"LENM").map(|&(ei, el)| parse_lenm(&d[ei..ei + el])).unwrap_or_default();
    // Block table, offsets relative to `sys` (which starts at the PSIN magic).
    let mut tab = Vec::new();
    let mut o = 8;
    while o + 16 <= sys.len() && sys[o + 8..o + 16] == [0xaa; 8] {
        tab.push((le32(&sys, o), le32(&sys, o + 4)));
        o += 16;
    }
    let mut blocks = Vec::new();
    for (h, len) in tab {
        o = (o + 15) & !15;
        blocks.push((h, len, if o + len as usize <= sys.len() { o } else { usize::MAX }));
        o += len as usize;
    }
    let root = sec.get(b"LRSC").and_then(|&(ri, rl)| {
        (rl >= 0x14 && d.get(ri..ri + 5) == Some(b"0DRPz"))
            .then(|| le32(d, ri + 0x10) as usize)
            .filter(|&b| b >= 1 && b <= blocks.len())
    });
    Some(Pso { res: Resource { sys, gfx: Vec::new(), gfx_base: 0 }, structs, struct64, enums, blocks, root })
}

impl Pso {
    pub fn meta(&self) -> Meta<'_> {
        Meta { r: &self.res, structs: self.structs.clone(), blocks: self.blocks.clone(), pso: true }
    }

    /// Look up an enum value's name hash from `LENM`.
    pub fn enum_value_hash(&self, enum_hash: u32, value: i64) -> Option<u32> {
        self.enums.get(&enum_hash)?.values.iter().find(|v| v.value == value).map(|v| v.name_hash)
    }

    /// Look up an enum value's resolved identifier name (via the executable's
    /// `enum_values.txt` table), if known.
    pub fn enum_value_name(&self, enum_hash: u32, value: i64) -> Option<&'static str> {
        crate::meta7a::enum_value_name(enum_hash, value)
    }

    /// The root object decoded to JSON (struct names as 64-bit hex).
    pub fn root_json(&self, depth: u32) -> Option<serde_json::Value> {
        let b = self.root?;
        let (h, _, o) = *self.blocks.get(b - 1)?;
        let mut v = self.meta().object(h, o, depth)?;
        if let Some(x) = self.struct64.get(&h) {
            v["_struct"] = serde_json::json!(format!("{x:016x}"));
        }
        Some(v)
    }
}

impl Pso {
    /// Root plus every block's objects by struct (64-bit hex keys) and any
    /// `LENM` enum definitions.
    pub fn to_json(&self) -> serde_json::Value {
        let m = self.meta();
        let mut objs = serde_json::Map::new();
        let mut hs: Vec<u32> = self.blocks.iter().map(|b| b.0).filter(|h| self.structs.contains_key(h)).collect();
        hs.sort();
        hs.dedup();
        for h in hs {
            let v: Vec<_> = m.objects(h).iter().filter_map(|&o| m.object(h, o, 0)).collect();
            if !v.is_empty() {
                objs.insert(self.struct64.get(&h).map(|x| format!("{x:016x}")).unwrap_or(format!("{h:08x}")), serde_json::Value::Array(v));
            }
        }
        if self.enums.is_empty() {
            return serde_json::json!({"root": self.root_json(0), "objects": objs});
        }
        let mut enum_list: Vec<&EnumDef> = self.enums.values().collect();
        enum_list.sort_by_key(|e| e.hash64);
        let mut enums_map = serde_json::Map::new();
        for ed in enum_list {
            let vals: Vec<_> = ed.values.iter().map(|v| {
                let mut obj = serde_json::json!({"value": v.value, "hash": format!("{:08x}", v.name_hash)});
                if let Some(name) = crate::meta7a::enum_value_name(ed.hash, v.value) {
                    obj["name"] = serde_json::json!(name);
                }
                obj
            }).collect();
            enums_map.insert(format!("{:016x}", ed.hash64), serde_json::Value::Array(vals));
        }
        serde_json::json!({"root": self.root_json(0), "objects": objs, "enums": enums_map})
    }
}

/// One field inside a legacy big-endian `PSCH` struct definition.
#[derive(Debug, Clone)]
pub struct Pso1Member {
    pub hash: u32,
    pub ty: u8,
    pub sub: u8,
    pub off: u16,
    pub ref_key: u32,
}

/// One struct definition decoded from a legacy big-endian `PSCH` section.
#[derive(Debug, Clone)]
pub struct Pso1Struct {
    pub hash: u32,
    pub size: u32,
    pub members: Vec<Pso1Member>,
}

/// Legacy big-endian RAGE PSO1 (`PSIN` + `PMAP` + `PSCH`).
pub struct Pso1 {
    /// Raw `PSIN` section bytes starting at the `PSIN` magic (`PMAP` block offsets
    /// are relative to byte 0 of this slice).
    pub psin: Vec<u8>,
    /// `PMAP` blocks: `(type_hash, psin_offset, byte_length)`.
    pub blocks: Vec<(u32, usize, usize)>,
    /// 1-based root block index from `PMAP + 0x00`.
    pub root: Option<usize>,
    pub structs: HashMap<u32, Pso1Struct>,
    pub enums: HashMap<u32, EnumDef>,
}

/// Parse a legacy big-endian `PMAP`/`PSCH` PSO1 file.
pub fn parse_pso1(d: &[u8]) -> Option<Pso1> {
    let sec = sections(d);
    let &(ii, il) = sec.get(b"PSIN")?;
    let &(pi, pl) = sec.get(b"PMAP")?;
    let &(si, sl) = sec.get(b"PSCH")?;
    if pl < 16 || sl < 4 {
        return None;
    }
    let psin = d[ii - 8..ii + il].to_vec();
    let pb = &d[pi..pi + pl];
    let root_id = be32_or0(pb, 0) as usize;
    let cnt = be16(pb, 8) as usize;
    if 16 + cnt * 16 > pl {
        return None;
    }
    let mut blocks = Vec::with_capacity(cnt);
    for i in 0..cnt {
        let bo = 16 + i * 16;
        let nh = be32_or0(pb, bo);
        let off = be32_or0(pb, bo + 4) as usize;
        let len = be32_or0(pb, bo + 12) as usize;
        blocks.push((nh, off, len));
    }
    let root = (root_id >= 1 && root_id <= blocks.len()).then_some(root_id);

    let sb = &d[si..si + sl];
    let scnt = be32_or0(sb, 0) as usize;
    if 4 + scnt * 8 > sl {
        return None;
    }
    let mut structs = HashMap::new();
    let mut enums = HashMap::new();
    for i in 0..scnt {
        let sh = be32_or0(sb, 4 + i * 8);
        let soff = be32_or0(sb, 8 + i * 8) as usize;
        let Some(ro) = soff.checked_sub(8) else { continue };
        if ro + 4 > sl {
            continue;
        }
        match sb[ro] {
            0 => {
                if ro + 12 > sl {
                    continue;
                }
                let mc = be16(sb, ro + 2) as usize;
                let size = be32_or0(sb, ro + 4);
                let mut members = Vec::with_capacity(mc.min((sl - ro - 12) / 12));
                for mi in 0..mc {
                    let mo = ro + 12 + mi * 12;
                    if mo + 12 > sl {
                        break;
                    }
                    members.push(Pso1Member {
                        hash: be32_or0(sb, mo),
                        ty: sb[mo + 4],
                        sub: sb[mo + 5],
                        off: be16(sb, mo + 6),
                        ref_key: be32_or0(sb, mo + 8),
                    });
                }
                structs.insert(sh, Pso1Struct { hash: sh, size, members });
            }
            1 => {
                let ec = be16(sb, ro + 2) as usize;
                let mut values = Vec::with_capacity(ec.min((sl - ro - 4) / 16));
                for k in 0..ec {
                    let eo = ro + 4 + k * 16;
                    if eo + 16 > sl {
                        break;
                    }
                    let name_hash = be32_or0(sb, eo);
                    let value = be64(sb, eo + 8) as i64;
                    values.push(EnumValue { value, name_hash });
                }
                enums.insert(sh, EnumDef { hash64: sh as u64, hash: sh, values });
            }
            _ => {}
        }
    }
    Some(Pso1 { psin, blocks, root, structs, enums })
}

impl Pso1 {
    fn ptr_ref(&self, p: usize) -> Option<(u32, usize, usize)> {
        if p + 8 > self.psin.len() {
            return None;
        }
        let w0 = be32_or0(&self.psin, p);
        let w1_le = le32(&self.psin, p + 4);
        if w0 == 0 && w1_le == 0 {
            return None;
        }
        let bi = (w0 & 0xfff) as usize;
        let off = ((w1_le as usize) << 12) | ((w0 >> 20) as usize);
        let &(bh, boff, blen) = self.blocks.get(bi.checked_sub(1)?)?;
        (off < blen && boff.saturating_add(off) <= self.psin.len()).then_some((bh, boff + off, blen - off))
    }

    fn elem_size(&self, el: &Pso1Member) -> usize {
        match el.ty {
            0x00..=0x02 => 1,
            0x03 | 0x04 => 2,
            0x05..=0x07 | 0x0e => 4,
            0x08 | 0x24 => 8,
            0x09 => 12,
            0x0a | 0x14 => 16,
            0x0b => match el.sub {
                0x02 | 0x0e => 8,
                0x03 => 16,
                _ => 4,
            },
            0x0c => {
                if el.sub == 0x00 {
                    self.structs.get(&el.ref_key).map_or(0, |s| s.size as usize)
                } else {
                    8
                }
            }
            0x0d | 0x10 => 16,
            0x0f => match el.sub {
                0x01 => 2,
                0x02 => 1,
                0x04 => 8,
                _ => 4,
            },
            0x13 => 64,
            _ => 0,
        }
    }

    fn decode_val(
        &self,
        sd_mems: &[Pso1Member],
        parent_mems: Option<&[Pso1Member]>,
        m: &Pso1Member,
        p: usize,
        depth: u32,
    ) -> serde_json::Value {
        use serde_json::{json, Value};
        if depth > 16 || p >= self.psin.len() {
            return Value::Null;
        }
        let d = &self.psin;
        match m.ty {
            0x00 => json!(d[p] != 0),
            0x01 => json!(d[p] as i8),
            0x02 => json!(d[p]),
            0x03 => json!(be16(d, p) as i16),
            0x04 => json!(be16(d, p)),
            0x05 => json!(be32_or0(d, p) as i32),
            0x06 => json!(be32_or0(d, p)),
            0x07 => json!(bef32(d, p)),
            0x08 => json!([bef32(d, p), bef32(d, p + 4)]),
            0x09 => json!([bef32(d, p), bef32(d, p + 4), bef32(d, p + 8)]),
            0x0a | 0x14 => json!([bef32(d, p), bef32(d, p + 4), bef32(d, p + 8), bef32(d, p + 12)]),
            0x13 => json!((0..4).map(|c| [bef32(d, p + c * 16), bef32(d, p + c * 16 + 4), bef32(d, p + c * 16 + 8)]).collect::<Vec<_>>()),
            0x24 => json!(be64(d, p)),
            0x0e => {
                let v = be32_or0(d, p) as i32 as i64;
                if let Some(nm) = crate::meta7a::enum_value_name(m.ref_key, v) {
                    json!(nm)
                } else {
                    json!(v)
                }
            }
            0x0f => match m.sub {
                0x01 => json!(be16(d, p)),
                0x02 => json!(d[p]),
                0x04 => json!(be64(d, p)),
                _ => json!(be32_or0(d, p)),
            },
            0x0b => match m.sub {
                0x02 => match self.ptr_ref(p) {
                    Some((_, so, rem)) => {
                        let b = d.get(so..(so + rem.min(4096)).min(d.len())).unwrap_or(&[]);
                        let end = b.iter().position(|&c| c == 0).unwrap_or(b.len());
                        json!(String::from_utf8_lossy(&b[..end]))
                    }
                    None => Value::Null,
                },
                0x03 => {
                    if let Some(&b15) = d.get(p + 15) {
                        if b15 & 0x80 != 0 {
                            let n = ((b15 & 0x7f) as usize).min(15);
                            let b = d.get(p..p + n).unwrap_or(&[]);
                            let end = b.iter().position(|&c| c == 0).unwrap_or(b.len());
                            return json!(String::from_utf8_lossy(&b[..end]));
                        }
                    }
                    let ln = be16(d, p + 8) as usize;
                    match self.ptr_ref(p) {
                        Some((_, so, rem)) => {
                            let b = d.get(so..(so + rem.min(ln).min(4096)).min(d.len())).unwrap_or(&[]);
                            let end = b.iter().position(|&c| c == 0).unwrap_or(b.len());
                            json!(String::from_utf8_lossy(&b[..end]))
                        }
                        None => Value::Null,
                    }
                }
                0x07 | 0x08 | 0x0a => json!(be32_or0(d, p)),
                0x0e => json!(format!("{:016x}", be64(d, p))),
                _ => Value::Null,
            },
            0x0c => match m.sub {
                0x00 => self.decode_obj(m.ref_key, p, parent_mems, depth + 1).unwrap_or(Value::Null),
                0x03 | 0x04 => match self.ptr_ref(p) {
                    Some((bh, bo, _)) => {
                        let sh = if m.sub == 0x03 && m.ref_key != 0 { m.ref_key } else { bh };
                        self.decode_obj(sh, bo, None, depth + 1).unwrap_or(Value::Null)
                    }
                    None => Value::Null,
                },
                _ => Value::Null,
            },
            0x0d => {
                let el_idx = (m.ref_key & 0xffff) as usize;
                let el = sd_mems.get(el_idx).or_else(|| parent_mems.and_then(|pm| pm.get(el_idx)));
                let Some(el) = el else { return json!([]) };
                let esz = self.elem_size(el);
                if esz == 0 {
                    return json!([]);
                }
                match m.sub {
                    0x00 => {
                        let cnt = be16(d, p + 8) as usize;
                        let Some((_, base, _)) = self.ptr_ref(p) else { return json!([]) };
                        json!((0..cnt.min(50_000)).map(|i| self.decode_val(sd_mems, parent_mems, el, base + i * esz, depth + 1)).collect::<Vec<_>>())
                    }
                    0x0a => {
                        let cnt = be32_or0(d, p) as usize;
                        let Some((_, base, _)) = self.ptr_ref(p + 8) else { return json!([]) };
                        json!((0..cnt.min(50_000)).map(|i| self.decode_val(sd_mems, parent_mems, el, base + i * esz, depth + 1)).collect::<Vec<_>>())
                    }
                    0x01 | 0x04 => {
                        let cnt = (m.ref_key >> 16) as usize;
                        json!((0..cnt.min(50_000)).map(|i| self.decode_val(sd_mems, parent_mems, el, p + i * esz, depth + 1)).collect::<Vec<_>>())
                    }
                    _ => json!([]),
                }
            }
            0x10 => match m.sub {
                0x01 => {
                    let cnt = be16(d, p + 16) as usize;
                    let Some((bh, base, _)) = self.ptr_ref(p + 8) else { return json!([]) };
                    let esz = self.structs.get(&bh).map_or(0, |s| s.size as usize);
                    if esz == 0 {
                        return json!([]);
                    }
                    json!((0..cnt.min(50_000)).filter_map(|i| self.decode_obj(bh, base + i * esz, Some(sd_mems), depth + 1)).collect::<Vec<_>>())
                }
                0x03 => {
                    let groups = (be32_or0(d, p) as usize).min(4096);
                    let Some((bh, base, _)) = self.ptr_ref(p + 8) else { return json!([]) };
                    let esz = self.structs.get(&bh).map_or(0, |s| s.size as usize);
                    if esz == 0 {
                        return json!([]);
                    }
                    let gsz = 16 + 16 * esz;
                    let mut out = Vec::new();
                    for g in 0..groups {
                        let go = base + g * gsz;
                        if go + gsz > d.len() {
                            break;
                        }
                        for slot in 0..16 {
                            if d[go + slot] < 0x80 {
                                if let Some(obj) = self.decode_obj(bh, go + 16 + slot * esz, Some(sd_mems), depth + 1) {
                                    out.push(json!({
                                        "key": obj.get(crate::meta7a::field_name(0x6098_a50e)),
                                        "value": obj.get(crate::meta7a::field_name(0x063f_a3f2)),
                                    }));
                                }
                            }
                        }
                    }
                    json!(out)
                }
                _ => json!([]),
            },
            _ => Value::Null,
        }
    }

    fn decode_obj(&self, sh: u32, o: usize, parent_mems: Option<&[Pso1Member]>, depth: u32) -> Option<serde_json::Value> {
        let sd = self.structs.get(&sh)?;
        if depth > 16 || o + sd.size as usize > self.psin.len() {
            return None;
        }
        let mut map = serde_json::Map::new();
        map.insert("_struct".into(), serde_json::json!(format!("{sh:08x}")));
        if let Some(n) = crate::meta7a::struct_name(sh) {
            map.insert("_struct_name".into(), serde_json::json!(n));
        }
        for m in &sd.members {
            if m.hash == 0x100 {
                continue;
            }
            let v = self.decode_val(&sd.members, parent_mems, m, o + m.off as usize, depth);
            map.insert(crate::meta7a::field_name(m.hash), v);
        }
        Some(serde_json::Value::Object(map))
    }

    /// The root object decoded to JSON.
    pub fn root_json(&self) -> Option<serde_json::Value> {
        let b = self.root?;
        let &(h, o, _) = self.blocks.get(b - 1)?;
        self.decode_obj(h, o, None, 0)
    }

    /// Root plus every `PMAP` struct block's objects and `PSCH` enum definitions.
    pub fn to_json(&self) -> serde_json::Value {
        let mut objs = serde_json::Map::new();
        let mut hs: Vec<u32> = self.blocks.iter().map(|b| b.0).filter(|h| self.structs.contains_key(h)).collect();
        hs.sort();
        hs.dedup();
        for h in hs {
            let sz = self.structs.get(&h).map_or(0, |s| s.size as usize);
            if sz == 0 {
                continue;
            }
            let mut arr = Vec::new();
            for &(bh, bo, bl) in &self.blocks {
                if bh == h {
                    for k in 0..(bl / sz) {
                        if let Some(obj) = self.decode_obj(h, bo + k * sz, None, 0) {
                            arr.push(obj);
                        }
                    }
                }
            }
            if !arr.is_empty() {
                objs.insert(format!("{h:08x}"), serde_json::Value::Array(arr));
            }
        }
        if self.enums.is_empty() {
            return serde_json::json!({"format": "pso1", "root": self.root_json(), "objects": objs});
        }
        let mut enum_list: Vec<&EnumDef> = self.enums.values().collect();
        enum_list.sort_by_key(|e| e.hash);
        let mut enums_map = serde_json::Map::new();
        for ed in enum_list {
            let vals: Vec<_> = ed
                .values
                .iter()
                .map(|v| {
                    let mut obj = serde_json::json!({"value": v.value, "hash": format!("{:08x}", v.name_hash)});
                    if let Some(name) = crate::meta7a::enum_value_name(ed.hash, v.value) {
                        obj["name"] = serde_json::json!(name);
                    }
                    obj
                })
                .collect();
            enums_map.insert(format!("{:08x}", ed.hash), serde_json::Value::Array(vals));
        }
        serde_json::json!({"format": "pso1", "root": self.root_json(), "objects": objs, "enums": enums_map})
    }
}

/// Decode either a little-endian `LSCH` PSO or a legacy big-endian `PMAP`/`PSCH` PSO1 to JSON.
pub fn to_json_any(d: &[u8]) -> Option<serde_json::Value> {
    if let Some(p) = parse(d) {
        return Some(p.to_json());
    }
    parse_pso1(d).map(|p| p.to_json())
}

/// Inspect schema identities before walking any instance graph. World/entity
/// resources remain directory inventory entries; only proved catalog families
/// receive a recursive object decode during ordinary preparation.
pub fn catalog_json(d: &[u8], families:&[u32]) -> Option<serde_json::Value> {
    if let Some(p)=parse(d) {
        return families.iter().any(|h|p.structs.contains_key(h)).then(||p.to_json());
    }
    let p=parse_pso1(d)?;
    families.iter().any(|h|p.structs.contains_key(h)).then(||p.to_json())
}

