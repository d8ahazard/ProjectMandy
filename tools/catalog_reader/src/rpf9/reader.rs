//! High-level RPF9 archive reader with automatic key discovery.

use anyhow::{bail, Context, Result};
use crate::rpf9::crypto::{CryptoContext, TAG_IV};
use crate::rpf9::entry::{self, Entry};
use crate::rpf9::header::{Header, HEADER_SIZE};

pub struct Archive<'a> {
    data: &'a [u8],
    header: Header,
    entries: Vec<Entry>,
    key_index: usize,
}

impl<'a> Archive<'a> {
    pub fn open(data: &'a [u8], crypto: &CryptoContext) -> Result<Self> {
        let header = Header::parse(data)?;
        let end = header.payload_start as usize;
        if end > data.len() || end <= HEADER_SIZE {
            bail!("payload_start {end:#x} out of bounds");
        }
        let ciphertext = &data[HEADER_SIZE..end];
        let declared = header.entry_count as usize;
        let archive_end = (data.len() as u64).saturating_sub(u64::from(header.trailer_size));

        if declared>1_000_000 { bail!("archive declares more than one million entries"); }
        for index in 0..crypto.key_count() {
            let schedule=crypto.schedule(index)?;
            let mut plain=ciphertext.to_vec();schedule.decrypt_cbc(&mut plain,&TAG_IV);
            if let Some(entries)=entry::directory(&plain,data,end as u64,archive_end,declared){
                return Ok(Self{data,header,entries,key_index:index});
            }
        }
        if declared==0{return Ok(Self{data,header,entries:Vec::new(),key_index:0});}
        bail!("no complete normal/compact table recovered; declared {declared} entries")
    }

    pub fn header(&self) -> &Header { &self.header }
    pub fn entries(&self) -> &[Entry] { &self.entries }
    pub fn key_index(&self) -> usize { self.key_index }
    pub fn data(&self) -> &[u8] { self.data }

    /// Extension guessed from the entry's content; zlib heads are inflated first.
    pub fn sniff(&self, entry: &Entry) -> &'static str {
        sniff_ext(&self.head(entry, 16))
    }

    /// First `n` content bytes of an entry, inflating zlib heads.
    pub fn head(&self, entry: &Entry, n: usize) -> Vec<u8> {
        use std::io::Read;
        let start = (entry.offset as usize).min(self.data.len());
        let end = (start + entry.size as usize).min(self.data.len());
        let raw = &self.data[start..end];
        if !entry.is_zlib(self.data) { return raw[..raw.len().min(n)].to_vec(); }
        let mut head = Vec::new();
        let _ = flate2::read::ZlibDecoder::new(raw).take(n as u64).read_to_end(&mut head);
        head
    }

    pub fn read_entry(&self, entry: &Entry) -> Result<Vec<u8>> {
        Ok(self.read_entry_blocks(entry)?.concat())
    }

    /// Entry content as its separately inflated zlib blocks (one block if stored raw).
    /// Paged resources keep their system and graphics segments on block boundaries.
    pub fn read_entry_blocks(&self, entry: &Entry) -> Result<Vec<Vec<u8>>> {
        let start = entry.offset as usize;
        let end = start + entry.size as usize;
        if end > self.data.len() {
            bail!("entry #{} overflows archive ({end:#x} > {:#x})", entry.index, self.data.len());
        }
        let raw = &self.data[start..end];
        if !entry.is_zlib(self.data) {
            return Ok(vec![raw[..entry.raw_len() as usize].to_vec()]);
        }
        // A resource of more than 64 KiB is one zlib stream per 64 KiB, all inside this entry's
        // stored span; the declared decoded size counts every part.
        let limit=entry.decoded_size.unwrap_or(MAX_DECODED as u64);
        if limit>MAX_DECODED as u64{bail!("entry #{} decoded size exceeds bounded reader limit",entry.index);}
        // Compact records carry the decoded length in their first word.
        let expected=entry.decoded_size.map(|v|v as usize)
            .or_else(||(entry.size_hint!=0).then_some(entry.size_hint as usize).filter(|&n|n<=MAX_DECODED));
        let blocks = inflate_zlib_chain_sized(raw,limit as usize,expected)?;
        let total: usize = blocks.iter().map(Vec::len).sum();
        if let Some(d) = entry.decoded_size.filter(|&d| d != total as u64) {
            bail!("entry #{} inflates to {total:#x} bytes in {} parts, but its record declares {d:#x}", entry.index, blocks.len());
        }
        Ok(blocks)
    }
}

/// Sets each entry's name hash from the column; 0 is a placeholder (joaat of ""), not a name.
fn name(entries: &mut [Entry], hashes: &[u32]) {
    for e in entries { e.name_hash = hashes.get(e.index).copied().filter(|&h| h != 0); }
}

/// A payload stored as `raw`, as `read_entry` returns it.
pub fn decode(raw: &[u8]) -> Result<Vec<u8>> {
    Ok(if entry::zlib_head(raw) { inflate_zlib_chain(raw)?.concat() } else { raw.to_vec() })
}

const MAX_DECODED:usize=512<<20;

fn inflate_zlib_chain(data: &[u8]) -> Result<Vec<Vec<u8>>> {
    inflate_zlib_chain_limit(data,MAX_DECODED)
}

fn inflate_zlib_chain_limit(data:&[u8],limit:usize)->Result<Vec<Vec<u8>>> {
    inflate_zlib_chain_sized(data,limit,None)
}

fn complete_pso(prefix:&[Vec<u8>],tail:&[u8])->bool {
    let mut data=prefix.concat();data.extend_from_slice(tail);
    if !data.starts_with(b"PSIN"){return false;}
    let mut at=0usize;let mut last=[0u8;4];
    while at+8<=data.len(){
        let tag=&data[at..at+4];
        if ![b"PSIN",b"LSCH",b"LENM",b"LSNS",b"LGID",b"LRSC",b"CHKS"].iter().any(|known|tag==*known){return false;}
        let size=u32::from_be_bytes(data[at+4..at+8].try_into().unwrap())as usize;
        if size<8||at.checked_add(size).is_none_or(|end|end>data.len()){return false;}
        last.copy_from_slice(tag);at+=size;
    }
    at==data.len()&&last==*b"CHKS"
}

fn inflate_zlib_chain_sized(data:&[u8],limit:usize,expected:Option<usize>)->Result<Vec<Vec<u8>>> {
    use flate2::{Decompress,FlushDecompress,Status};
    let mut out=Vec::new();let mut pos=0usize;let mut total=0usize;
    // Every group but the last inflates to the first group's size; a group
    // that does not compress is stored raw at a 16-byte boundary.
    let mut group=0usize;let mut short_group=false;let mut stored_raw=false;
    while pos<data.len(){
        if !entry::zlib_head(&data[pos..]){
            let Some(remaining)=expected.and_then(|n|n.checked_sub(total)).filter(|_|pos>0) else {
                if pos==0{bail!("invalid zlib chain header at {pos:#x}");}
                bail!("non-padding or missing zlib stream after decoded block at {pos:#x}");
            };
            if group<1<<16||group%(1<<16)!=0||short_group||pos%16!=0||remaining==0{bail!("non-padding or missing zlib stream after decoded block at {pos:#x}");}
            if remaining<=group {
                if remaining.next_multiple_of(16)!=data.len()-pos||!data[pos+remaining..].iter().all(|byte|*byte==0){
                    bail!("raw final group at {pos:#x} differs from the declared extent");
                }
                out.push(data[pos..pos+remaining].to_vec());total+=remaining;pos=data.len();
            }else{
                if pos+group>data.len(){bail!("raw group at {pos:#x} overruns the stored extent");}
                out.push(data[pos..pos+group].to_vec());total+=group;pos+=group;
            }
            stored_raw=true;continue;
        }
        let mut decoder=Decompress::new(true);let mut chunk=Vec::new();
        loop {
            let before_in=decoder.total_in();let before_out=decoder.total_out();
            let mut buffer=[0u8;65536];
            let status=decoder.decompress(&data[pos+before_in as usize..],&mut buffer,FlushDecompress::None)?;
            let produced=(decoder.total_out()-before_out)as usize;
            if total.checked_add(chunk.len()).and_then(|v|v.checked_add(produced)).is_none_or(|n|n>limit){bail!("zlib chain exceeds decoded byte bound");}
            chunk.extend_from_slice(&buffer[..produced]);
            if status==Status::StreamEnd{break;}
            if decoder.total_in()==before_in&&produced==0{bail!("truncated zlib chain stream at {pos:#x}");}
        }
        let consumed=decoder.total_in()as usize;
        if consumed==0{bail!("zlib stream made no progress");}
        if group==0{group=chunk.len();}
        short_group|=chunk.len()!=group;
        total+=chunk.len();out.push(chunk);pos+=consumed;
        if pos==data.len(){break;}
        // Streams may be contiguous. Never skip a valid unaligned next header.
        if entry::zlib_head(&data[pos..]){continue;}
        // Only verified zero padding up to the next 16-byte boundary is legal.
        let aligned=pos.checked_add(15).context("zlib offset overflow")?&!15;
        if aligned<=data.len()&&data[pos..aligned].iter().all(|b|*b==0){
            pos=aligned;
            if pos==data.len(){break;}
            if entry::zlib_head(&data[pos..]){continue;}
        }
        // Observed PSO entries can end with an uncompressed final group after
        // complete 1MiB compressed groups. Authorize this only with an exact
        // declared extent, verified stored padding and a complete section chain.
        if let Some(remaining)=expected.and_then(|n|n.checked_sub(total)) {
            if total>=1<<20&&total%(1<<20)==0&&remaining>0&&remaining<=1<<20
                &&remaining.next_multiple_of(16)==data.len()-pos
                &&data[pos+remaining..].iter().all(|byte|*byte==0)
                &&complete_pso(&out,&data[pos..pos+remaining]) {
                out.push(data[pos..pos+remaining].to_vec());pos=data.len();continue;
            }
        }
        if expected.is_none(){bail!("non-padding or missing zlib stream after decoded block at {pos:#x}");}
    }
    if stored_raw&&expected!=Some(total){bail!("raw groups inflate to {total:#x} bytes, not the declared extent");}
    Ok(out)
}

#[cfg(test)]
mod chain_tests {
    use super::*;
    fn compressed(raw:&[u8])->Vec<u8>{
        use std::io::Write;
        let mut z=flate2::write::ZlibEncoder::new(Vec::new(),flate2::Compression::default());z.write_all(raw).unwrap();z.finish().unwrap()
    }
    #[test]fn contiguous_and_zero_padded_streams(){
        let first=compressed(b"invented first block");assert_ne!(first.len()%16,0);
        let second=compressed(b"invented second block");
        let mut contiguous=first.clone();contiguous.extend(&second);
        assert_eq!(inflate_zlib_chain(&contiguous).unwrap().concat(),b"invented first blockinvented second block");
        let mut padded=first;padded.resize(padded.len().next_multiple_of(16),0);padded.extend(second);
        assert_eq!(inflate_zlib_chain(&padded).unwrap().concat(),b"invented first blockinvented second block");
    }
    #[test]fn truncated_corrupt_and_nonpadding_are_errors(){
        let original=compressed(b"invented payload");
        let mut truncated=original.clone();truncated.pop();assert!(inflate_zlib_chain(&truncated).is_err());
        let mut corrupt=original.clone();let last=corrupt.len()-1;corrupt[last]^=1;assert!(inflate_zlib_chain(&corrupt).is_err());
        let mut tail=original;tail.extend([1,2,3]);assert!(inflate_zlib_chain(&tail).is_err());
    }
    #[test]fn declared_raw_final_pso_group_requires_complete_sections(){
        let mut prefix=vec![0u8;1<<20];prefix[..4].copy_from_slice(b"PSIN");prefix[4..8].copy_from_slice(&(1u32<<20).to_be_bytes());
        let mut tail=b"CHKS".to_vec();tail.extend(20u32.to_be_bytes());tail.extend([3u8;12]);
        let expected=prefix.len()+tail.len();let mut stored=compressed(&prefix);stored.resize(stored.len().next_multiple_of(16),0);stored.extend(&tail);stored.resize(stored.len().next_multiple_of(16),0);
        let mut decoded=prefix;decoded.extend(tail);
        assert_eq!(inflate_zlib_chain_sized(&stored,expected,Some(expected)).unwrap().concat(),decoded);
        assert!(inflate_zlib_chain_sized(&stored,expected,None).is_err());
        let last=stored.len()-1;stored[last]=1;assert!(inflate_zlib_chain_sized(&stored,expected,Some(expected)).is_err());
    }
    fn pad(mut v:Vec<u8>)->Vec<u8>{v.resize(v.len().next_multiple_of(16),0);v}
    fn noise(n:usize,seed:u32)->Vec<u8>{let mut x=seed;(0..n).map(|_|{x^=x<<13;x^=x>>17;x^=x<<5;x as u8}).collect()}
    #[test]fn raw_final_and_middle_groups_follow_the_group_size(){
        let group=1<<16;let first=vec![7u8;group];let raw_tail=noise(0x1978,1);
        let mut stored=pad(compressed(&first));stored.extend(pad(raw_tail.clone()));
        let mut decoded=first.clone();decoded.extend(&raw_tail);
        assert_eq!(inflate_zlib_chain_sized(&stored,1<<20,Some(decoded.len())).unwrap().concat(),decoded);
        assert!(inflate_zlib_chain_sized(&stored,1<<20,None).is_err());
        assert!(inflate_zlib_chain_sized(&stored,1<<20,Some(decoded.len()+16)).is_err());
        let raw_middle=noise(group,2);let last=vec![9u8;0x3920];
        let mut stored=pad(compressed(&first));stored.extend(&raw_middle);stored.extend(pad(compressed(&last)));
        let mut decoded=first.clone();decoded.extend(&raw_middle);decoded.extend(&last);
        assert_eq!(inflate_zlib_chain_sized(&stored,1<<20,Some(decoded.len())).unwrap().concat(),decoded);
        assert!(inflate_zlib_chain_sized(&stored,1<<20,Some(decoded.len()-1)).is_err());
    }
    #[test]fn resource_system_pages_may_precede_a_raw_tail(){
        let pages=vec![5u8;0x30000];let tail=noise(0x8d50,4);
        let mut stored=pad(compressed(&pages));stored.extend(pad(tail.clone()));
        let mut decoded=pages;decoded.extend(&tail);
        assert_eq!(inflate_zlib_chain_sized(&stored,1<<20,Some(decoded.len())).unwrap().concat(),decoded);
    }
    #[test]fn raw_group_after_a_short_stream_is_rejected(){
        let short=vec![7u8;0x8000];let mut stored=pad(compressed(&short));stored.extend(pad(noise(0x100,3)));
        assert!(inflate_zlib_chain_sized(&stored,1<<20,Some(0x8100)).is_err());
    }
    #[test]fn decoded_budget_covers_all_streams(){
        let mut chain=compressed(b"invented");chain.extend(compressed(b"second"));
        assert!(inflate_zlib_chain_limit(&chain,8).is_err());
    }
}

pub fn sniff_ext(data: &[u8]) -> &'static str {
    if data.len() < 4 { return "bin"; }
    match &data[..4] {
        b"9FPR" => "rpf",
        b"PSIN" => "psin",
        b"RBF0" => "rbf",
        b"ADAT" => "awc",
        b"SGD5" => "sgd5",
        b"RDS5" => "rds5",
        b"GFX\x00" | b"CFX\x00" => "gfx",
        [0x3C, 0x3F, 0x78, 0x6D] => "xml",   // <?xm
        [0xEF, 0xBB, 0xBF, 0x3C] => "xml",   // BOM + <
        _ if data.starts_with(b"0DRP") => "ydr",
        _ if data.starts_with(b"KB2") => "bk2",
        _ if data.starts_with(b"DDS ") => "dds",
        _ if data.starts_with(b"\x89PNG") => "png",
        _ => "bin",
    }
}
