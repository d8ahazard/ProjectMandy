// Adapted from SixNG GPL-3.0 ba3b9baa; recovered names/enum tables removed.
//! Self-describing metadata resources (`PRD0` resources of type 0x7a).
//!
//! Each one carries its own schema, like a PSO file packed into a resource:
//!
//! | Off  | Meaning |
//! |------|---------|
//! | 0x10 | `0DRP` + u8 0x7a |
//! | 0x20 | u32 number of root objects |
//! | 0x28 | ptr → struct table (32 bytes per struct) |
//! | 0x30 | ptr → enum table |
//! | 0x38 | ptr → instance table (16 bytes per block) |
//! | 0x48 | u16 structs, u16 enums, u16 instance blocks, u16 ? |
//!
//! Struct: u32 name hash, u32 signature, u32 flags, u32 0, u64 ptr → members,
//! u32 size, u16 0, u16 member count. Member (16 bytes): u32 name hash
//! (joaat of the field name; 0x100 = anonymous array element), u32 offset,
//! u8 type, u8 sub type, u16 reference (for arrays: index of the element
//! member), u32 extra. Instance block: u32 struct hash, u32 byte size,
//! u64 ptr; a block holds size / struct size consecutive objects.
//!
//! Map placement files (the GTA V `.ymap` equivalent) are these resources
//! with a root struct `d3593fa6` (map data) and entity structs `ce501483`
//! (0x90 bytes). Field names are joaat hashes; `position`, `rotation`,
//! `flags`, `extensions`, `entities`, `parent`, `block` resolve, the rest
//! are named by hash here.
use crate::resource::Resource;
use serde::Serialize;
use std::collections::{BTreeMap, HashMap};

pub fn joaat(s: &str) -> u32 {
    let mut h: u32 = 0;
    for c in s.to_ascii_lowercase().bytes() {
        h = h.wrapping_add(c as u32);
        h = h.wrapping_add(h << 10);
        h ^= h >> 6;
    }
    h = h.wrapping_add(h << 3);
    h ^= h >> 11;
    h.wrapping_add(h << 15)
}

/// Member types decoded as one plain value (no pointer, array, map or
/// embedded struct). Type codes are a family in the high nibble: 0x0_
/// bool, struct (05), pointer (07), 64-bit id (08); 0x1_ integers s8, u8,
/// s16, u16, s32, u32, s64, u64; 0x2_ f16, f32; 0x3_ vectors and matrices;
/// 0x4_ strings and hashes; 0x5_ arrays; 0x6_ enums (60-62) and bit sets
/// (63-68); 0x7_ maps. Checked against the executable's parser tables on
/// every meta file.
pub fn is_scalar_type(t: u8) -> bool {
    matches!(t, 0x01 | 0x08 | 0x10..=0x17 | 0x20 | 0x21 | 0x30..=0x36 | 0x42 | 0x44 | 0x4a | 0x4d | 0x4f | 0x60..=0x65 | 0x68)
}

/// Named values of the executable's enums (`enum_values.txt`): enum hash
/// -> value -> name.
pub fn enum_values()-> &'static HashMap<u32,BTreeMap<i64,&'static str>> { static M:std::sync::OnceLock<HashMap<u32,BTreeMap<i64,&'static str>>>=std::sync::OnceLock::new();M.get_or_init(HashMap::new) }

/// Name of one enum value (`enum_hash` is the member's `extra`), if the
/// executable's tables name it.
pub fn enum_value_name(enum_hash: u32, value: i64) -> Option<&'static str> {
    enum_values().get(&enum_hash)?.get(&value).copied()
}

/// A half float (member type 0x20) as f32. Infinity and NaN read as f32::MAX.
pub fn half(h: u16) -> f32 {
    let (s, e, f) = (if h & 0x8000 != 0 { -1.0f32 } else { 1.0 }, (h >> 10) & 0x1f, (h & 0x3ff) as f32);
    let x = match e {
        0 => f / 1024.0 * 2f32.powi(-14),
        31 => f32::MAX,
        _ => (1.0 + f / 1024.0) * 2f32.powi(e as i32 - 15),
    };
    s * x
}

#[derive(Debug, Clone, Serialize)]
pub struct Member {
    pub hash: u32,
    pub off: u32,
    pub ty: u8,
    pub sub: u8,
    pub reference: u16,
    /// u32 at +12: for embedded structs / pointers / arrays of structs, the
    /// struct name hash; for others a size or 0.
    pub extra: u32,
}

#[derive(Debug, Clone, Serialize)]
pub struct StructDef {
    pub hash: u32,
    pub size: u32,
    pub members: Vec<Member>,
}

pub struct Meta<'a> {
    pub r: &'a Resource,
    pub structs: HashMap<u32, StructDef>,
    /// (struct hash, byte size, sys offset)
    pub blocks: Vec<(u32, u32, usize)>,
    /// PSO file (`pso.rs`): pointers are pool references only.
    pub pso: bool,
}

pub const ENTITY: u32 = 0xce50_1483;
pub const MAPDATA: u32 = 0xd359_3fa6;

pub fn is_meta(r: &Resource) -> bool {
    r.sys.get(0x10..0x15) == Some(b"0DRPz")
}

/// Field names we could resolve (joaat). Everything else is reported as hex.
pub fn field_name(h:u32)->String{format!("{h:08x}")}

/// Struct names that resolve: the map formats' struct hashes are the
/// case-sensitive joaat of the GTA V type names, with `::` written as `__`.
pub fn struct_name(_h:u32)->Option<&'static str>{None}

impl<'a> Meta<'a> {
    pub fn parse(r: &'a Resource) -> Option<Self> {
        if !is_meta(r) {
            return None;
        }
        let nst = r.u16(0x48) as usize;
        let nbl = r.u16(0x4C) as usize;
        let st = r.sys_off(r.u64(0x28))?;
        let mut structs = HashMap::new();
        for i in 0..nst {
            let o = st + 32 * i;
            let hash = r.u32(o);
            let mp = r.sys_off(r.u64(o + 0x10))?;
            let size = r.u32(o + 0x18);
            let mc = r.u16(o + 0x1E) as usize;
            let members = (0..mc)
                .map(|k| {
                    let m = mp + 16 * k;
                    Member { hash: r.u32(m), off: r.u32(m + 4), ty: r.sys.get(m + 8).copied().unwrap_or(0), sub: r.sys.get(m + 9).copied().unwrap_or(0), reference: r.u16(m + 10), extra: r.u32(m + 12) }
                })
                .collect();
            structs.insert(hash, StructDef { hash, size, members });
        }
        let it = r.sys_off(r.u64(0x38))?;
        // Keep every block in place (pool refs index them 1-based); a block in
        // the graphics pages resolves only for resources loaded with
        // `Resource::load_meta`, otherwise its offset is usize::MAX.
        let blocks = (0..nbl)
            .map(|i| {
                let o = it + 16 * i;
                (r.u32(o), r.u32(o + 4), r.meta_off(r.u64(o + 8)).unwrap_or(usize::MAX))
            })
            .collect();
        Some(Meta { r, structs, blocks, pso: false })
    }

    /// Resolve a pointer field: a pool reference into the instance blocks
    /// (u64 with the 1-based block index in the low 12 bits and the byte
    /// offset in bits 20+) or, failing that, a real system
    /// or graphics pointer (`0x5xxxxxxx` / `0x6xxxxxxx`).
    ///
    /// Pool references come first: one whose byte offset is 0x500-0x5FF or
    /// 0x600-0x6FF with a zero low byte (`0x5000_0003` = block 3, offset
    /// 0x500) also reads as a real pointer to a few bytes into the page,
    /// which turned 1.8% of prop-batch instances into garbage. In the map
    /// resources no pointer, array or map member needs the real reading.
    pub fn ptr(&self, v: u64) -> Option<(u32, usize)> {
        if let Some(p) = self.pool_ref(v) {
            return Some(p);
        }
        if !self.pso {
            if let Some(o) = self.r.meta_off(v) {
                return Some((0, o));
            }
        }
        None
    }

    /// A pool reference: (struct hash of the block, sys offset).
    fn pool_ref(&self, v: u64) -> Option<(u32, usize)> {
        let bi = (v & 0xFFF) as usize;
        let off = (v >> 20) as usize;
        let &(h, size, o) = self.blocks.get(bi.checked_sub(1)?)?;
        (off < size as usize && o != usize::MAX).then_some((h, o + off))
    }

    /// The root instance block: the first block of a struct that no member
    /// of any struct refers to (the top-level object). Blocks of plain values
    /// (hashes below 0x100: float, u8, u16, u32 and pointer arrays) and of
    /// nested structs are skipped. The header has no root index: +0x4A is the
    /// enum count, which only matched the root block by chance (14 of 131
    /// non-map resources in the minigame pack).
    pub fn root_block(&self) -> Option<(u32, usize)> {
        let referenced: std::collections::HashSet<u32> = self.structs.values().flat_map(|s| s.members.iter().map(|m| m.extra)).collect();
        let usable = |&&(h, _, o): &&(u32, u32, usize)| o != usize::MAX && self.structs.contains_key(&h);
        let pick = self.blocks.iter().filter(usable).find(|b| !referenced.contains(&b.0)).or_else(|| self.blocks.iter().find(usable))?;
        Some((pick.0, pick.2))
    }

    /// Objects of one struct type: sys offsets.
    pub fn objects(&self, hash: u32) -> Vec<usize> {
        let Some(sd) = self.structs.get(&hash) else { return vec![] };
        let sz = sd.size.max(1) as usize;
        let mut v = Vec::new();
        for &(h, size, o) in &self.blocks {
            if h == hash && o != usize::MAX {
                for k in 0..size as usize / sz {
                    if o + (k + 1) * sz <= self.r.sys.len() {
                        v.push(o + k * sz);
                    }
                }
            }
        }
        v
    }

    /// Decode the scalar fields of an object (arrays/pointers/structs skipped).
    pub fn scalars(&self, hash: u32, o: usize, skip: &[u32]) -> BTreeMap<String, serde_json::Value> {
        self.scalars_by_hash(hash, o, skip).into_iter().map(|(h, v)| (field_name(h), v)).collect()
    }

    /// Like [`Meta::scalars`], keyed by the member's name hash. Readers that
    /// pick fields by hash use this one, so a newly resolved field name does
    /// not change what they find.
    pub fn scalars_by_hash(&self, hash: u32, o: usize, skip: &[u32]) -> BTreeMap<u32, serde_json::Value> {
        let mut out = BTreeMap::new();
        let Some(sd) = self.structs.get(&hash) else { return out };
        for m in &sd.members {
            if m.hash == 0x100 || skip.contains(&m.off) {
                continue;
            }
            if !is_scalar_type(m.ty) {
                continue;
            }
            let Some(v) = self.value(sd, m, o + m.off as usize, 0) else { continue };
            out.insert(m.hash, v);
        }
        out
    }
}

impl<'a> Meta<'a> {
    /// Byte size of an array element member (0 if unknown).
    fn elem_size(&self, el: &Member) -> usize {
        match el.ty {
            0x01 | 0x10 | 0x11 | 0x60 => 1,
            0x12 | 0x13 => 2,
            0x20 | 0x61 => 2,
            0x14 | 0x15 | 0x4a | 0x4d | 0x21 | 0x62 => 4,
            0x32 => 12,
            0x31 | 0x33 | 0x34 => 16,
            0x35 => 48,
            0x36 => 64,
            0x08 | 0x4f | 0x07 | 0x16 | 0x17 | 0x30 | 0x42 => 8,
            0x44 => 16,
            // An array of arrays: each element is a 16-byte array header.
            0x52 => 16,
            0x05 => self.structs.get(&el.extra).map(|x| x.size as usize).unwrap_or(0),
            _ => 0,
        }
    }

    fn value(&self, sd: &StructDef, m: &Member, p: usize, depth: u32) -> Option<serde_json::Value> {
        use serde_json::json;
        let r = self.r;
        let f = |i: usize| json!(r.f32(p + 4 * i));
        Some(match m.ty {
            0x10 => json!(r.sys.get(p).map(|&x| x as i8)),
            0x11 | 0x60 => json!(r.sys.get(p).copied()),
            0x12 => json!(r.u16(p) as i16),
            0x13 => json!(r.u16(p)),
            0x14 => json!(r.u32(p) as i32),
            0x15 | 0x4a => json!(r.u32(p)),
            0x16 => json!(r.u64(p) as i64),
            0x17 => json!(r.u64(p)),
            0x21 => f(0),
            0x30 => json!([f(0), f(1)]),
            // 3x3 and 3x4 matrices: three or four 16-byte columns.
            0x35 => json!((0..3).map(|c| [r.f32(p + 16 * c), r.f32(p + 16 * c + 4), r.f32(p + 16 * c + 8)]).collect::<Vec<_>>()),
            0x36 => json!((0..4).map(|c| [r.f32(p + 16 * c), r.f32(p + 16 * c + 4), r.f32(p + 16 * c + 8)]).collect::<Vec<_>>()),
            // Enums: 8-, 16- and 32-bit values (0x60 is above, with u8).
            0x61 => json!(r.u16(p)),
            0x62 => json!(r.u32(p)),
            0x32 | 0x33 => json!([f(0), f(1), f(2)]),
            0x34 | 0x31 => json!([f(0), f(1), f(2), f(3)]),
            0x08 | 0x4f => json!(format!("{:016x}", r.u64(p))),
            0x05 => self.object(m.extra, p, depth + 1).unwrap_or_else(|| json!({"struct": format!("{:08x}", m.extra)})),
            // Polymorphic pointers (extra 0) take the struct of the block they point into.
            0x07 => match self.ptr(r.u64(p)) {
                Some((h, o)) => self.object(if m.extra != 0 { m.extra } else { h }, o, depth + 1).unwrap_or_else(|| json!({"ptr": o})),
                None => serde_json::Value::Null,
            },
            0x52 => {
                let n = r.u16(p + 8) as usize;
                let el = sd.members.get(m.reference as usize)?;
                let Some((_, base)) = self.ptr(r.u64(p)) else { return Some(json!([])) };
                let esz = self.elem_size(el);
                if esz == 0 || n > 100_000 {
                    return Some(json!({"array": n, "elem_type": el.ty, "elem_extra": format!("{:08x}", el.extra)}));
                }
                json!((0..n).filter_map(|i| self.value(sd, el, base + i * esz, depth)).collect::<Vec<_>>())
            }
            0x01 => json!(r.sys.get(p).map(|&x| x != 0)),
            // Map (PSO): u32 group count, u32 entry count, u64 pointer to
            // the first of `groups` consecutive hash-table group structs
            // (16 control bytes `b8794c89`, 16 slots `93c495af`); only the
            // occupied slots ({key, value}) are returned.
            0x75 => {
                let Some((h, o)) = self.ptr(r.u64(p + 8)) else { return Some(json!([])) };
                let size = self.structs.get(&h).map_or(0, |s| s.size as usize);
                let groups = (r.u32(p) as usize).clamp(1, 4096);
                let mut out = Vec::new();
                for g in 0..if size == 0 { 1 } else { groups } {
                    if g > 0 && o + (g + 1) * size > r.sys.len() {
                        break;
                    }
                    let Some(t) = self.object(h, o + g * size, depth + 1) else { break };
                    let (Some(ctrl), Some(slots)) = (t.get(field_name(0xb879_4c89)).and_then(|x| x.as_array()), t.get(field_name(0x93c4_95af)).and_then(|x| x.as_array())) else {
                        if g == 0 {
                            return Some(t);
                        }
                        break;
                    };
                    out.extend(ctrl.iter().zip(slots).filter(|(c, _)| c.as_u64().is_some_and(|c| c < 0x80)).map(|(_, sl)| json!({"key": sl.get(field_name(0x6098_a50e)), "value": sl.get(field_name(0x063f_a3f2))})));
                }
                json!(out)
            }
            // Map (PSO open-addressed flat table, 16 bytes): u32 capacity,
            // u32 entry count, u64 pool reference to `capacity` consecutive
            // entry structs ({`6098a50e` key, `063fa3f2` value}); empty slots
            // have a zero key.
            0x73 => {
                let cap = r.u32(p) as usize;
                let count = r.u32(p + 4) as usize;
                if count == 0 {
                    return Some(json!([]));
                }
                let Some((h, base)) = self.ptr(r.u64(p + 8)) else { return Some(json!([])) };
                let Some(esd) = self.structs.get(&h) else {
                    return Some(json!({"map": count, "struct": format!("{h:08x}")}));
                };
                let esz = esd.size as usize;
                if esz == 0 || cap > 200_000 {
                    return Some(json!({"map": count, "struct": format!("{h:08x}")}));
                }
                let key_m = esd.members.iter().find(|mm| mm.hash == 0x6098_a50e).or_else(|| esd.members.first());
                let mut out = Vec::with_capacity(count.min(4096));
                for i in 0..cap {
                    let eo = base + i * esz;
                    if eo + esz > r.sys.len() {
                        break;
                    }
                    let occupied = match key_m {
                        Some(km) => {
                            let kp = eo + km.off as usize;
                            match km.ty {
                                0x16 | 0x17 | 0x08 | 0x4f => r.u64(kp) != 0,
                                0x44 => r.sys.get(kp + 15).is_some_and(|&b| b & 0x80 != 0) || r.u64(kp) != 0,
                                _ => r.u32(kp) != 0,
                            }
                        }
                        None => r.u32(eo) != 0,
                    };
                    if !occupied {
                        continue;
                    }
                    if let Some(obj) = self.object(h, eo, depth + 1) {
                        out.push(json!({
                            "key": obj.get(field_name(0x6098_a50e)),
                            "value": obj.get(field_name(0x063f_a3f2)),
                        }));
                    }
                }
                json!(out)
            }
            // Map (meta, 24 bytes): u64 1, u64 pool reference, u16 count,
            // u16 capacity. The reference points at `count` consecutive entry
            // structs ({`6098a50e` key, `063fa3f2` value}, struct taken from
            // the block). Empty maps point at block 0.
            0x71 => {
                let n = r.u16(p + 16) as usize;
                let Some((h, base)) = self.ptr(r.u64(p + 8)) else { return Some(json!([])) };
                let esz = self.structs.get(&h).map_or(0, |s| s.size as usize);
                if esz == 0 || n > 100_000 {
                    return Some(json!({"map": n, "struct": format!("{h:08x}")}));
                }
                json!((0..n).filter_map(|i| self.object(h, base + i * esz, depth + 1)).collect::<Vec<_>>())
            }
            // Bit set / flags: `reference` bits, stored as 64-bit words, lowest
            // first. Printed as one hex number (16 digits per word, highest
            // word first), so a set of up to 64 bits is its single word.
            // 0x63, 0x64, 0x65 and 0x68 store the bits in 8-, 16-, 32- and
            // 64-bit words (the member sizes in every meta file agree);
            // `reference` 0 (one 256-bit set) takes 32 bytes.
            0x63 | 0x64 | 0x65 | 0x68 => {
                let wb = match m.ty { 0x63 => 1, 0x64 => 2, 0x65 => 4, _ => 8 };
                let bits = if m.reference == 0 { 256 } else { m.reference as usize };
                let words = bits.div_ceil(wb * 8).clamp(1, 64);
                let bytes = r.sys.get(p..p + words * wb).unwrap_or(&[]);
                json!(bytes.iter().rev().map(|b| format!("{b:02x}")).collect::<String>())
            }
            // 32-bit namespaced hash (`atFinalHashString`, `sub` = namespace id).
            0x4d => json!(r.u32(p)),
            // Array, count first (PSO): u32 count, u32 capacity, u64 pointer.
            0x5c => {
                let n = r.u32(p) as usize;
                let el = sd.members.get(m.reference as usize)?;
                let esz = self.elem_size(el);
                let Some((_, base)) = self.ptr(r.u64(p + 8)) else { return Some(json!([])) };
                if esz == 0 || n > 100_000 {
                    return Some(json!({"array": n, "elem_type": el.ty, "elem_extra": format!("{:08x}", el.extra)}));
                }
                json!((0..n).filter_map(|i| self.value(sd, el, base + i * esz, depth)).collect::<Vec<_>>())
            }
            // Inline fixed array: `extra` elements of the referenced member.
            0x50 => {
                let el = sd.members.get(m.reference as usize)?;
                let esz = self.elem_size(el);
                let n = m.extra as usize;
                if esz == 0 || n > 100_000 {
                    return Some(json!({"inline_array": n, "elem_type": el.ty}));
                }
                json!((0..n).filter_map(|i| self.value(sd, el, p + i * esz, depth)).collect::<Vec<_>>())
            }
            // Fixed-capacity array with a count: `extra` elements of the
            // referenced member, then a u32 count of the used ones (the
            // game pads the rest after loading).
            0x53 => {
                let el = sd.members.get(m.reference as usize)?;
                let esz = self.elem_size(el);
                let cap = m.extra as usize;
                if esz == 0 || cap > 100_000 {
                    return Some(json!({"inline_array": cap, "elem_type": el.ty}));
                }
                let n = (r.u32(p + cap * esz) as usize).min(cap);
                json!((0..n).filter_map(|i| self.value(sd, el, p + i * esz, depth)).collect::<Vec<_>>())
            }
            // Half float (2 bytes).
            0x20 => json!(half(r.u16(p))),
            // Strings: 0x42 a pointer to NUL-terminated text; 0x44 an
            // `atString` (16 bytes) using small-string optimization when byte
            // 15 has bit 7 set (inline UTF-8 of length `b15 & 0x7f` in bytes
            // 0..n), otherwise a pool pointer followed by a u16 length.
            0x42 => match self.ptr(r.u64(p)) {
                Some((_, o)) => {
                    let b = r.sys.get(o..(o + 4096).min(r.sys.len())).unwrap_or(&[]);
                    let end = b.iter().position(|&c| c == 0).unwrap_or(b.len());
                    json!(String::from_utf8_lossy(&b[..end]))
                }
                None => serde_json::Value::Null,
            },
            0x44 => match self.read_at_string(p) {
                Some(s) => json!(s),
                None => serde_json::Value::Null,
            },
            _ => json!({"type": m.ty, "sub": m.sub, "hex": r.sys.get(p..p + 16).map(|b| b.iter().map(|x| format!("{x:02x}")).collect::<String>())}),
        })
    }

    /// Read a 16-byte `0x44` (`atString`) value at `p`, supporting both
    /// small-string optimization (`sys[p + 15] & 0x80 != 0`, up to 15 inline
    /// bytes) and heap pool pointers (`ptr` at `+0`, `u16` byte length at `+8`).
    pub fn read_at_string(&self, p: usize) -> Option<String> {
        let r = self.r;
        if let Some(&b15) = r.sys.get(p + 15) {
            if b15 & 0x80 != 0 {
                let n = ((b15 & 0x7f) as usize).min(15);
                let b = r.sys.get(p..p + n)?;
                let end = b.iter().position(|&c| c == 0).unwrap_or(b.len());
                return Some(String::from_utf8_lossy(&b[..end]).into_owned());
            }
        }
        let (_, o) = self.ptr(r.u64(p))?;
        let max = (r.u16(p + 8) as usize).min(65_536);
        let b = r.sys.get(o..(o + max).min(r.sys.len()))?;
        let end = b.iter().position(|&c| c == 0).unwrap_or(b.len());
        Some(String::from_utf8_lossy(&b[..end]).into_owned())
    }

    /// Every field of one object, recursing into embedded structs, pointers
    /// and arrays (depth-limited). Field names are joaat hashes unless known.
    pub fn object(&self, hash: u32, o: usize, depth: u32) -> Option<serde_json::Value> {
        let sd = self.structs.get(&hash)?;
        if depth > 16 {
            return Some(serde_json::json!({"struct": format!("{hash:08x}"), "depth_limit": true}));
        }
        let mut out = serde_json::Map::new();
        out.insert("_struct".into(), serde_json::json!(format!("{hash:08x}")));
        if let Some(n) = struct_name(hash) {
            out.insert("_struct_name".into(), serde_json::json!(n));
        }
        for m in &sd.members {
            if m.hash == 0x100 {
                continue;
            }
            if let Some(v) = self.value(sd, m, o + m.off as usize, depth) {
                out.insert(field_name(m.hash), v);
            }
        }
        Some(serde_json::Value::Object(out))
    }

    /// One member of an object (by member name hash), decoded like
    /// [`Meta::object`] does: arrays, pointers and embedded structs followed.
    pub fn member_value(&self, hash: u32, o: usize, member: u32) -> Option<serde_json::Value> {
        let sd = self.structs.get(&hash)?;
        let m = sd.members.iter().find(|m| m.hash == member)?;
        self.value(sd, m, o + m.off as usize, 0)
    }

    /// Schema: struct hash -> size, instance count, members as hash:type:extra.
    pub fn schema(&self) -> serde_json::Value {
        let mut v = serde_json::Map::new();
        for (h, sd) in &self.structs {
            let mut s = serde_json::json!({"size": sd.size, "count": self.objects(*h).len(),
                "members": sd.members.iter().map(|m| format!("{:08x}:{:02x}:{:08x}", m.hash, m.ty, m.extra)).collect::<Vec<_>>()});
            if let Some(n) = struct_name(*h) {
                s["name"] = serde_json::json!(n);
            }
            v.insert(format!("{h:08x}"), s);
        }
        serde_json::Value::Object(v)
    }

    /// The root object (header +0x4A) decoded in full, arrays and pointers
    /// followed through pool references.
    pub fn dump(&self) -> serde_json::Value {
        let roots: Vec<_> = self.root_block().and_then(|(h, o)| self.object(h, o, 0)).into_iter().collect();
        let mut v = serde_json::json!({"schema": self.schema(), "roots": roots});
        let en = self.enum_names();
        if !en.is_empty() {
            v["enum_names"] = serde_json::json!(en);
        }
        v
    }

    /// Value names of the enum members (types 0x60-0x62, and arrays of
    /// them) of this resource's structs, by field name: value -> name.
    /// Only values named in the executable's enum tables are listed, so a
    /// value missing here is unknown, not invalid.
    pub fn enum_names(&self) -> BTreeMap<String, BTreeMap<i64, &'static str>> {
        let mut out: BTreeMap<String, BTreeMap<i64, &'static str>> = BTreeMap::new();
        for sd in self.structs.values() {
            for m in &sd.members {
                if m.hash == 0x100 {
                    continue;
                }
                // an array's element is the member its `reference` points at
                let el = if matches!(m.ty, 0x50..=0x5f) { sd.members.get(m.reference as usize) } else { Some(m) };
                let Some(el) = el.filter(|e| matches!(e.ty, 0x60..=0x62)) else { continue };
                let Some(vals) = enum_values().get(&el.extra) else { continue };
                out.entry(field_name(m.hash)).or_default().extend(vals.iter().map(|(&v, &n)| (v, n)));
            }
        }
        out
    }

    /// Every instance of every struct (hash 0x100 and up), decoded in full,
    /// by struct hash. Some resources keep their records in blocks the root
    /// does not point to (they are referenced by index or hash), so the root
    /// dump alone misses them. At most `cap` instances per struct.
    pub fn instances(&self, cap: usize) -> serde_json::Value {
        let mut v = serde_json::Map::new();
        for h in self.structs.keys().filter(|&&h| h >= 0x100) {
            let objs: Vec<_> = self.objects(*h).into_iter().take(cap).filter_map(|o| self.object(*h, o, 0)).collect();
            if !objs.is_empty() {
                v.insert(format!("{h:08x}"), serde_json::Value::Array(objs));
            }
        }
        serde_json::Value::Object(v)
    }
}

