//! Read-only prelaunch archive reader. Derived bytes never enter the package.
mod meta7a; mod pso; mod resource;
mod rpf9 { pub mod crypto; pub mod entry; pub mod header; pub mod reader; }
use anyhow::{bail, Context, Result};
use rpf9::{crypto::CryptoContext, reader::Archive};
use serde_json::{json, Value};
use std::{collections::HashSet, fs::{self, File}, io::Write, path::{Path, PathBuf}, time::{Duration, Instant}};

const FAMILY_MAGIC: [[u8; 4]; 7] = [
    [0x8e,0x9b,0x3b,0x4e], [0x7e,0x53,0x31,0x41], [0x5d,0xce,0x18,0x27],
    [0x50,0x4f,0x86,0x5e], [0x44,0xab,0x24,0x6f], [0xfb,0x4b,0xf4,0x3f], [0xaa,0x38,0xaa,0x57]];
// Format identities, not item keys or recovered catalog data.
const CATALOG_SCHEMAS:&[u32]=&[0xf795e8ba,0xbc92474a,0xd9660a3b,0xe59aa857,0xeb66d086];
const VEHICLE_SCHEMAS:&[u32]=&[0xe59aa857,0xd9660a3b];

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum ScanPolicy { Full, MetadataFirst }

impl ScanPolicy {
    fn from_request(request:&Value)->Result<Self> {
        match request.get("scan_policy").and_then(Value::as_str).unwrap_or("full") {
            "full"=>Ok(Self::Full),
            // A partial preparation handoff cannot satisfy a strict installation
            // or explicit qualification audit, even when the caller asks for it.
            "metadata-first" if request["catalog_mode"]=="prepared"=>Ok(Self::MetadataFirst),
            "metadata-first"=>bail!("metadata-first scanning requires catalog_mode=prepared; full installation and qualification audits require full traversal"),
            _=>bail!("unsupported catalog scan policy"),
        }
    }
    fn name(self)->&'static str {match self {Self::Full=>"full",Self::MetadataFirst=>"metadata-first"}}
    fn defers(self,root:&str)->bool {self==Self::MetadataFirst&&!metadata_root(root)}
}

fn metadata_root(root:&str)->bool {
    Path::new(root).file_name().and_then(|n|n.to_str()).is_some_and(|name|
        ["common.rpf","data.rpf","script.rpf","packs.rpf"].iter().any(|known|name.eq_ignore_ascii_case(known)))
}

fn directory_header(data:&[u8])->Result<rpf9::header::Header> {
    let header=rpf9::header::Header::parse(data)?;
    let end=data.len().checked_sub(header.trailer_size as usize).context("archive trailer exceeds its file")?;
    if header.payload_start as usize<=rpf9::header::HEADER_SIZE||header.payload_start as usize>end {
        bail!("archive directory extent is outside the file");
    }
    if header.entry_count>1_000_000{bail!("archive declares more than one million entries");}
    Ok(header)
}

fn progress(message:&str)->Result<()> {
    println!("LARP_PROGRESS {message}");std::io::stdout().flush()?;Ok(())
}

fn directory_progress(message:&str,completed:usize,total:usize)->Result<()> {
    println!("LARP_CATALOG_PROGRESS {}",json!({"message":message,"completed":completed,"total":total,"unit":"archive-directories"}));
    std::io::stdout().flush()?;Ok(())
}

struct EntryProgress { examined:usize, last_emit:Instant }
impl EntryProgress {
    fn new()->Self {Self{examined:0,last_emit:Instant::now()}}
    fn entry(&mut self,root:&str,path:&str,completed:usize,total:usize)->Result<()> {
        self.examined+=1;
        // No logging or clock call per ordinary entry. The count is the
        // current directory's processed entries, never whole-game coverage.
        if (completed==total||completed%256==0)&&self.last_emit.elapsed()>=Duration::from_millis(500) {
            progress(&format!("Metadata entries {root}:{path} {completed}/{total}; {} examined across opened directories",self.examined))?;
            self.last_emit=Instant::now();
        }
        Ok(())
    }
}

fn u16_at(data:&[u8], at:usize)->Result<usize> {Ok(u16::from_le_bytes(data.get(at..at+2).context("truncated PE field")?.try_into()?)as usize)}
fn u32_at(data:&[u8], at:usize)->Result<usize> {Ok(u32::from_le_bytes(data.get(at..at+4).context("truncated PE field")?.try_into()?)as usize)}
fn permutation(bytes:&[u8])->bool {
    if bytes.len()!=256{return false;}
    let mut seen=[0u64;4];for &b in bytes{let (word,bit)=((b/64)as usize,1u64<<(b%64));if seen[word]&bit!=0{return false;}seen[word]|=bit;}true
}

/// Discover layout-valid local input bytes, then require a complete real TOC
/// decode. File offsets and expanded schedules are not compiled into this tool.
fn local_crypto(exe:&[u8], proof_archive:&[u8])->Result<CryptoContext> {
    if exe.get(..2)!=Some(b"MZ"){bail!("input is not a supported executable");}
    let pe=u32_at(exe,0x3c)?;if exe.get(pe..pe+4)!=Some(b"PE\0\0"){bail!("missing PE header");}
    let count=u16_at(exe,pe+6)?;let sections=pe+24+u16_at(exe,pe+20)?;
    if count>96{bail!("unsupported PE section count");}
    let mut ranges=Vec::new();
    for i in 0..count{let at=sections+i*40;let name=exe.get(at..at+8).context("PE section truncated")?;
        if name.starts_with(b".rdata")||name.starts_with(b".data\0") {
            let size=u32_at(exe,at+16)?;let off=u32_at(exe,at+20)?;
            if off.checked_add(size).is_none_or(|end|end>exe.len()){bail!("PE section extends past input");}
            ranges.push((off,size));
        }
    }
    let mut key_offsets=Vec::new();
    for &(off,size) in &ranges {for at in (off..off+size).step_by(4){
        if at+0x10f4>off+size{break;}
        if FAMILY_MAGIC.iter().any(|magic|exe[at..at+4]==*magic)&&
            (0..16).all(|i|permutation(&exe[at+244+i*256..at+244+(i+1)*256])){key_offsets.push(at);}
    }}
    if key_offsets.is_empty()||key_offsets.len()>256{bail!("local executable does not expose a bounded schedule family");}
    let keys=key_offsets.iter().flat_map(|&at|exe[at..at+0x10f4].iter().copied()).collect::<Vec<_>>();
    for &(off,size) in &ranges {for at in (off..off+size.saturating_sub(0x5000)).step_by(16){
        if !permutation(&exe[at..at+256])||!(1..16).all(|i|permutation(&exe[at+i*256..at+(i+1)*256])){continue;}
        if let Ok(crypto)=CryptoContext::from_bytes(exe[at..at+0x5000].to_vec(),keys.clone()){
            if Archive::open(proof_archive,&crypto).is_ok(){return Ok(crypto);}
        }
    }}
    bail!("no local table family recovered a complete archive directory")
}

fn safe_relative(value:&str)->Result<&Path> {
    let path=Path::new(value);
    if path.is_absolute()||path.components().any(|c|!matches!(c,std::path::Component::Normal(_))){bail!("archive path escapes the installation");}
    Ok(path)
}

fn walk(data:&[u8], crypto:&CryptoContext, root:&str, path:&str, depth:usize,
        output:&Path, rows:&mut Vec<Value>, blockers:&mut Vec<String>, progress:&mut EntryProgress)->Result<()> {
    if depth>16{bail!("archive nesting exceeds 16 levels");}
    let archive=Archive::open(data,crypto)?;
    walk_entries(&archive,crypto,root,path,depth,output,rows,blockers,progress)
}

fn walk_entries(archive:&Archive<'_>,crypto:&CryptoContext,root:&str,path:&str,depth:usize,
        output:&Path,rows:&mut Vec<Value>,blockers:&mut Vec<String>,progress:&mut EntryProgress)->Result<()> {
    for (completed,entry) in archive.entries().iter().enumerate(){
        let id=if path.is_empty(){entry.index.to_string()}else{format!("{path}/{}",entry.index)};
        let head=archive.head(entry,64);let kind=if head.get(16..21)==Some(b"0DRPz"){"meta7a"}else{rpf9::reader::sniff_ext(&head)};
        let mut row=json!({"archive":root,"entry":id,"kind":kind,"stored_bytes":entry.size,"declared_bytes":entry.decoded_size,"name_hash":entry.name_hash});
        if kind=="rpf"{
            let raw=if !entry.is_zlib(archive.data()) {
                let at=entry.offset as usize;let len=entry.raw_len()as usize;
                archive.data().get(at..at+len).context("nested archive extent differs")?
            }else{&[]};
            let result=if !raw.is_empty(){walk(raw,crypto,root,&id,depth+1,output,rows,blockers,progress)}
                else if entry.decoded_size.unwrap_or(entry.size)<=512<<20{
                    archive.read_entry(entry).and_then(|raw|walk(&raw,crypto,root,&id,depth+1,output,rows,blockers,progress))
                }else{Err(anyhow::anyhow!("compressed nested archive exceeds bounded decode; a streaming decoder is required"))};
            if let Err(error)=result{blockers.push(format!("{root}:{id}: {error}"));row["error"]=error.to_string().into();}
        }else if ["psin","meta7a"].contains(&kind) ||
            (["rbf","xml"].contains(&kind)&&metadata_root(root)){
            if entry.decoded_size.unwrap_or(entry.size)>64<<20{
                blockers.push(format!("{root}:{id}: metadata exceeds 64MiB bound"));
            }else{
                match archive.read_entry(entry){
                    Ok(raw)=>{let safe_root=root.as_bytes().iter().map(|&b|if b.is_ascii_alphanumeric()||b"._-".contains(&b){(b as char).to_string()}else{format!("%{b:02X}")}).collect::<String>();
                        let name=format!("{}-{}.{}",safe_root,id.replace('/',"-"),kind);
                        let mut text_bank=false;
                        let decoded=if kind=="psin" {pso::catalog_json(&raw,CATALOG_SCHEMAS)} else if kind=="meta7a" {
                            let res=resource::Resource{sys:raw.clone(),gfx:Vec::new(),gfx_base:0};
                            meta7a::Meta::parse(&res).and_then(|m|{
                                text_bank=m.blocks.iter().any(|&(kind,_,_)|kind==0xa8478889);
                                // Definitions can sit in blocks the root never references.
                                CATALOG_SCHEMAS.iter().any(|h|m.structs.contains_key(h)).then(||{
                                    let objects=VEHICLE_SCHEMAS.iter().filter_map(|&h|{
                                        let rows:Vec<Value>=m.objects(h).into_iter().take(4096).filter_map(|o|m.object(h,o,0)).collect();
                                        (!rows.is_empty()).then(||(format!("{h:08x}"),Value::Array(rows)))
                                    }).collect::<serde_json::Map<_,_>>();
                                    json!({"root":m.root_block().and_then(|(h,o)|m.object(h,o,0)),"schema":m.schema(),"objects":objects})
                                })
                            })
                        }else{None};
                        row["metadata_examined"]=true.into();row["catalog_family"]=decoded.is_some().into();
                        if decoded.is_some()||text_bank||["rbf","xml"].contains(&kind){fs::write(output.join(&name),&raw)?;row["payload"]=name.clone().into();}
                        if let Some(mut decoded)=decoded{
                            if kind=="psin"&&decoded.get("root").is_some_and(|v|!v.is_null()){if let Some(object)=decoded.as_object_mut(){object.remove("objects");}}
                            let typed=format!("{name}.json");fs::write(output.join(&typed),serde_json::to_vec(&decoded)?)?;row["typed"]=typed.into();
                        }}
                    Err(error)=>{blockers.push(format!("{root}:{id}: {error}"));row["error"]=error.to_string().into();}
                }
            }
        }
        rows.push(row);
        progress.entry(root,path,completed+1,archive.entries().len())?;
    }
    Ok(())
}

fn run(request:&Path, destination:&Path)->Result<bool> {
    let request:Value=serde_json::from_slice(&fs::read(request)?)?;
    if request["schema"]!="ProjectMandy.CatalogPreparationRequest"||request["version"]!=1{bail!("unsupported preparation request");}
    let policy=ScanPolicy::from_request(&request)?;
    let root=PathBuf::from(request["game_directory"].as_str().context("installation path missing")?);
    let archives=request["installation"]["archives"].as_array().context("archive inventory missing")?;
    if archives.len()>4096{bail!("archive inventory exceeds 4096 top-level directories");}
    let mut requested_paths=HashSet::new();
    for value in archives {
        let relative=value["path"].as_str().context("archive path missing")?;
        safe_relative(relative)?;
        if !requested_paths.insert(relative.to_ascii_lowercase()){bail!("archive inventory repeats a top-level path");}
    }
    let proof=archives.iter().filter_map(|v|v["bytes"].as_u64().map(|n|(n,v))).filter(|(n,_)|*n>64&&*n<=1<<20).min_by_key(|(n,_)|*n).context("no small directory proof archive found")?.1;
    let proof_path=root.join(safe_relative(proof["path"].as_str().context("archive path missing")?)?);
    let exe=fs::read(root.join("game_scarlett_master.exe"))?;let crypto=local_crypto(&exe,&fs::read(proof_path)?)?;
    let parent=destination.parent().context("output directory missing")?;let payloads=parent.join("metadata");fs::create_dir(&payloads)?;
    let mut rows=Vec::new();let mut blockers=Vec::new();let mut directories=Vec::new();let mut deferred=Vec::new();
    let mut entries=EntryProgress::new();let mut parsed_headers=0usize;let mut parsed_directories=0usize;
    let mut root_entries=0usize;let mut deferred_entries=0usize;let mut metadata_attempted=0usize;
    for (completed,value) in archives.iter().enumerate(){
        let relative=value["path"].as_str().context("archive path missing")?;let path=root.join(safe_relative(relative)?);
        directory_progress(&format!("Reading installed archive directory {relative}"),completed,archives.len())?;
        let result=(||->Result<()> {
            let file=File::open(path)?;
            // Mapping does not copy the archive. Deferred asset archives need
            // only a structurally bounded header; their table dialect may be
            // irrelevant/unsupported. Never call its TOC a decoded directory.
            let map=unsafe{memmap2::MmapOptions::new().map(&file)?};
            let header=directory_header(&map)?;let declared=header.entry_count as usize;
            parsed_headers+=1;root_entries+=declared;
            let defer=policy.defers(relative);
            if defer {
                let reason="Heavy asset archive payloads and nested directories deferred to preparation-only runtime metadata";
                directories.push(json!({"archive":relative,"entries":declared,"directory_header_complete":true,"directory_complete":false,"count_basis":"declared-header","table_decoded":false,"directory_bytes":header.payload_start as usize-rpf9::header::HEADER_SIZE,"payload_scan":"deferred"}));
                deferred.push(json!({"archive":relative,"entries":declared,"count_basis":"declared-header","table_decoded":false,"reason":reason}));deferred_entries+=declared;
                rows.push(json!({"archive":relative,"kind":"deferred_archive","entries":declared,"count_basis":"declared-header","table_decoded":false,"directory_header_complete":true,"directory_complete":false,"payloads_examined":0,"nested_inventory_complete":false,"reason":reason}));
                progress(&format!("Archive {relative}: {declared} header-declared root entries; table, payload and nested traversal deferred"))?;
            }else{
                metadata_attempted+=1;
                let archive=match Archive::open(&map,&crypto){Ok(archive)=>archive,Err(error)=>{
                    directories.push(json!({"archive":relative,"entries":declared,"directory_header_complete":true,"directory_complete":false,"count_basis":"declared-header","table_decoded":false,"payload_scan":"failed","error":error.to_string()}));
                    return Err(error);
                }};
                let count=archive.entries().len();
                if count!=declared{bail!("archive directory count differs from its header");}
                parsed_directories+=1;
                directories.push(json!({"archive":relative,"entries":count,"directory_header_complete":true,"directory_complete":true,"count_basis":"decoded-table","table_decoded":true,"payload_scan":"full"}));
                progress(&format!("Indexing installed metadata: {relative}; {count} root entries"))?;
                walk_entries(&archive,&crypto,relative,"",0,&payloads,&mut rows,&mut blockers,&mut entries)?;
            }
            Ok(())
        })();
        if let Err(error)=result{
            blockers.push(format!("{relative}: {error}"));
            if let Some(row)=directories.iter_mut().find(|row|row["archive"]==relative){row["error"]=error.to_string().into();}
            else{directories.push(json!({"archive":relative,"directory_header_complete":false,"directory_complete":false,"error":error.to_string()}));}
        }
        directory_progress(&format!("Archive headers {}/{} processed; {parsed_headers} valid, {parsed_directories} tables decoded, {root_entries} header-declared root entries, {deferred_entries} deferred",completed+1,archives.len()),completed+1,archives.len())?;
    }
    fs::write(parent.join("archive-inventory.private.json"),serde_json::to_vec(&rows)?)?;
    // A complete byte inventory is not a completed item mapper. Keep this
    // explicit until all domain definitions/localization links are decoded.
    blockers.push("Typed item-definition, category/body and application relationship resolver has not completed all three domains".into());
    let directories_complete=parsed_directories==archives.len();
    let headers_complete=parsed_headers==archives.len();
    let metadata_roots=archives.iter().filter(|value|value["path"].as_str().is_some_and(metadata_root)).count();
    let handoff=policy==ScanPolicy::MetadataFirst&&headers_complete&&metadata_attempted==metadata_roots&&directories.len()==archives.len()
        &&deferred.iter().all(|row|row["entries"].as_u64().is_some());
    let full_inventory=policy==ScanPolicy::Full&&directories_complete&&blockers.len()==1;
    let report=json!({"schema":"ProjectMandy.InstallationCatalog","version":1,"status":if handoff{"runtime_required"}else{"blocked"},"scan_policy":policy.name(),
        "title_sha256":request["installation"]["title_sha256"],"locale":request["locale"],"generation":request["generation"],
        "coverage_complete":false,"archive_inventory_complete":full_inventory,"nested_inventory_complete":full_inventory,
        "archive_directory_headers_complete":headers_complete,"archive_directories_complete":directories_complete,"runtime_handoff_ready":handoff,
        "archive_directories":directories,"archive_directories_requested":archives.len(),"archive_directory_headers_parsed":parsed_headers,"archive_directories_parsed":parsed_directories,
        "archive_entries":entries.examined+deferred_entries,"archive_root_entries":root_entries,"metadata_entries_examined":entries.examined,
        "archive_entries_count_basis":"examined-metadata-plus-declared-deferred-roots","archive_root_entries_count_basis":"declared-header",
        "deferred_archives":deferred,"deferred_entries":deferred_entries,
        "domains":{"wardrobe":{"discovered":0,"resolved":0,"non_player":0,"unresolved":0},"weapons":{"discovered":0,"resolved":0,"non_player":0,"unresolved":0},"vehicles":{"discovered":0,"resolved":0,"non_player":0,"unresolved":0}},
        "items":[],"blockers":blockers,"source_reader":{"donor":"nineforge0/forge9","revision":"4381033b41de3bcddb2ef2c267ceaa14a5ccf5e6","dictionary_included":false}});
    fs::write(destination,serde_json::to_vec(&report)?)?;Ok(false)
}

#[cfg(test)]
mod scan_policy_tests {
    use super::*;
    #[test]fn audit_defaults_to_full_traversal(){assert_eq!(ScanPolicy::from_request(&json!({})).unwrap(),ScanPolicy::Full);}
    #[test]fn partial_policy_cannot_claim_strict_or_qualification_coverage(){
        for mode in ["installation","qualification",""]{
            assert!(ScanPolicy::from_request(&json!({"scan_policy":"metadata-first","catalog_mode":mode})).is_err());
        }
        assert!(ScanPolicy::from_request(&json!({"scan_policy":"typo","catalog_mode":"prepared"})).is_err());
    }
    #[test]fn metadata_policy_scans_metadata_roots_and_defers_assets(){
        let policy=ScanPolicy::from_request(&json!({"scan_policy":"metadata-first","catalog_mode":"prepared"})).unwrap();
        for path in ["common.rpf","data.rpf","script.rpf","packs.rpf","folder/Common.RPF"]{assert!(!policy.defers(path));}
        for path in ["levels.rpf","pack/core_bvh4.rpf","audio.rpf","movies.rpf"]{assert!(policy.defers(path));assert!(!ScanPolicy::Full.defers(path));}
    }
    #[test]fn deferred_header_requires_bounded_directory_and_count(){
        let mut bytes=vec![0u8;128];bytes[..4].copy_from_slice(&rpf9::header::MAGIC.to_le_bytes());
        bytes[4..8].copy_from_slice(&80u32.to_le_bytes());bytes[0x24..0x28].copy_from_slice(&103u32.to_le_bytes());
        assert_eq!(directory_header(&bytes).unwrap().entry_count,103);
        bytes[4..8].copy_from_slice(&129u32.to_le_bytes());assert!(directory_header(&bytes).is_err());
        bytes[4..8].copy_from_slice(&80u32.to_le_bytes());bytes[0x24..0x28].copy_from_slice(&1_000_001u32.to_le_bytes());assert!(directory_header(&bytes).is_err());
    }
}

fn main(){
    let mut args=std::env::args().skip(1);let mut request=None;let mut output=None;
    while let Some(arg)=args.next(){match arg.as_str(){"--request"=>request=args.next().map(PathBuf::from),"--output"=>output=args.next().map(PathBuf::from),_=>{eprintln!("unsupported argument");std::process::exit(2);}}}
    let result=request.zip(output).context("--request and --output are required").and_then(|(r,o)|run(&r,&o));
    match result{Ok(true)=>{},Ok(false)=>std::process::exit(3),Err(error)=>{eprintln!("Catalog preparation blocked: {error:#}");std::process::exit(2);}}
}
