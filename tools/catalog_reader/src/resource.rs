pub struct Resource{pub sys:Vec<u8>,pub gfx:Vec<u8>,pub gfx_base:usize}
impl Resource{pub fn meta_off(&self,p:u64)->Option<usize>{self.sys_off(p).or_else(||{let o=self.gfx_base+(p&0x0fffffff)as usize;(p>>28==6&&self.gfx_base>0&&o<self.sys.len()).then_some(o)})}
    pub fn u16(&self, o: usize) -> u16 {
        self.sys.get(o..o + 2).map(|b| u16::from_le_bytes([b[0], b[1]])).unwrap_or(0)
    }
    pub fn u32(&self, o: usize) -> u32 {
        self.sys.get(o..o + 4).map(|b| u32::from_le_bytes(b.try_into().unwrap())).unwrap_or(0)
    }
    pub fn u64(&self, o: usize) -> u64 {
        self.sys.get(o..o + 8).map(|b| u64::from_le_bytes(b.try_into().unwrap())).unwrap_or(0)
    }
    pub fn f32(&self, o: usize) -> f32 {
        f32::from_bits(self.u32(o))
    }
    /// Resolve a system pointer to an offset into `sys`.
    pub fn sys_off(&self, ptr: u64) -> Option<usize> {
        if ptr >> 28 == 5 {
            let o = (ptr & 0x0FFF_FFFF) as usize;
            if o < self.sys.len() {
                return Some(o);
            }
        }
        None
    }
    /// Resolve a graphics pointer to an offset into `gfx`.
    pub fn gfx_off(&self, ptr: u64) -> Option<usize> {
        if ptr >> 28 == 6 {
            let o = (ptr & 0x0FFF_FFFF) as usize;
            if o <= self.gfx.len() {
                return Some(o);
            }
        }
        None
    }
    pub fn cstr(&self, o: usize) -> Option<String> {
        let b = self.sys.get(o..)?;
        let end = b.iter().position(|&c| c == 0)?;
        let s = &b[..end];
        if s.is_empty() || s.len() > 256 || !s.iter().all(|&c| (0x20..0x7f).contains(&c)) {
            return None;
        }
        Some(String::from_utf8_lossy(s).to_string())
    }
}