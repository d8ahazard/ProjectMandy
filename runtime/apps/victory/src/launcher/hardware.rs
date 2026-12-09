//! Read-only DXGI adapter inventory. No driver tuning or GPU workload is started.
use std::ffi::c_void;
use windows_sys::core::GUID;
#[derive(Clone,Debug,Default)]pub(super) struct Hardware{
    pub gpu:String,pub vendor:u32,pub vram_mb:u64,pub ram_mb:u64,pub threads:u32,
}
#[repr(C)]struct Desc{description:[u16;128],vendor:u32,device:u32,subsystem:u32,revision:u32,vram:usize,system:usize,shared:usize,luid:[u32;2],flags:u32}
#[repr(C)]struct Memory{length:u32,load:u32,total:u64,available:u64,page:u64,page_available:u64,virtual_total:u64,virtual_available:u64,extended:u64}
#[link(name="dxgi")]unsafe extern "system"{fn CreateDXGIFactory1(iid:*const GUID,result:*mut *mut c_void)->i32;}
#[link(name="kernel32")]unsafe extern "system"{fn GlobalMemoryStatusEx(memory:*mut Memory)->i32;fn GetActiveProcessorCount(group:u16)->u32;}
struct Com(*mut c_void);
impl Com{unsafe fn method(&self,index:usize)->usize{unsafe{*(*(self.0 as *const *const usize)).add(index)}}}
impl Drop for Com{fn drop(&mut self){unsafe{let release:unsafe extern "system" fn(*mut c_void)->u32=std::mem::transmute(self.method(2));release(self.0);}}}
impl Hardware{
    pub fn detect()->Self{unsafe{
        let mut out=Self::default();out.threads=GetActiveProcessorCount(u16::MAX);let mut memory=Memory{length:size_of::<Memory>()as u32,load:0,total:0,available:0,page:0,page_available:0,virtual_total:0,virtual_available:0,extended:0};if GlobalMemoryStatusEx(&mut memory)!=0{out.ram_mb=memory.total>>20;}
        let mut raw=std::ptr::null_mut();let factory_iid=GUID::from_u128(0xc1b6694f_ff09_44a9_b03c_77900a0a1d17);let adapter_iid=GUID::from_u128(0x29038f61_3839_4626_91fd_086879011a05);
        if CreateDXGIFactory1(&factory_iid,&mut raw)<0||raw.is_null(){return out;}let factory=Com(raw);
        // dxgi1_6.h: IDXGIFactory6::EnumAdapterByGpuPreference, slot 29.
        let enumerate:unsafe extern "system" fn(*mut c_void,u32,u32,*const GUID,*mut *mut c_void)->i32=std::mem::transmute(factory.method(29));
        for index in 0..32{let mut raw=std::ptr::null_mut();if enumerate(factory.0,index,2,&adapter_iid,&mut raw)<0||raw.is_null(){break;}let adapter=Com(raw);
            // dxgi.h: IDXGIAdapter1::GetDesc1, slot 10. Prefer high-performance
            // hardware order just as the renderer does; skip software adapters.
            let get:unsafe extern "system" fn(*mut c_void,*mut Desc)->i32=std::mem::transmute(adapter.method(10));let mut desc:Desc=std::mem::zeroed();if get(adapter.0,&mut desc)<0||desc.flags&2!=0{continue;}
            let len=desc.description.iter().position(|c|*c==0).unwrap_or(128);out.gpu=String::from_utf16_lossy(&desc.description[..len]);out.vendor=desc.vendor;out.vram_mb=(desc.vram as u64)>>20;break;
        }out
    }}
    pub fn rtx(&self)->bool{self.vendor==0x10de&&self.gpu.to_uppercase().contains("RTX")}
    pub fn dlss_fg_candidate(&self)->bool{let n=self.gpu.to_uppercase();self.rtx()&&(n.contains("RTX 40")||n.contains("RTX 50")||n.contains("ADA")||n.contains("BLACKWELL"))}
    pub fn summary(&self)->String{if self.gpu.is_empty(){format!("GPU detection unavailable\n{:.1} GiB RAM  ·  {} CPU threads",self.ram_mb as f64/1024.,self.threads)}else{format!("{}\n{:.1} GiB VRAM  ·  {:.1} GiB RAM\n{} CPU threads",self.gpu,self.vram_mb as f64/1024.,self.ram_mb as f64/1024.,self.threads)}}
}
