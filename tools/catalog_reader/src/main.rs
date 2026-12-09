//! Read-only prelaunch archive reader. Derived bytes never enter the package.
mod meta7a; mod pso; mod resource;
mod rpf9 { pub mod crypto; pub mod entry; pub mod header; pub mod reader; }
use anyhow::{bail, Context, Result};
use rpf9::{crypto::CryptoContext, reader::Archive};
use serde_json::{json, Value};
use std::{fs::{self, File}, io::Write, path::{Path, PathBuf}};

const FAMILY_MAGIC: [[u8; 4]; 7] = [
    [0x8e,0x9b,0x3b,0x4e], [0x7e,0x53,0x31,0x41], [0x5d,0xce,0x18,0x27],
    [0x50,0x4f,0x86,0x5e], [0x44,0xab,0x24,0x6f], [0xfb,0x4b,0xf4,0x3f], [0xaa,0x38,0xaa,0x57]];
// Format identities, not item keys or recovered catalog data.
const CATALOG_SCHEMAS:&[u32]=&[0xf795e8ba,0xbc92474a,0xd9660a3b,0xe59aa857,0xeb66d086];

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
        output:&Path, rows:&mut Vec<Value>, blockers:&mut Vec<String>)->Result<()> {
    if depth>16{bail!("archive nesting exceeds 16 levels");}
    let archive=Archive::open(data,crypto)?;
    for entry in archive.entries(){
        let id=if path.is_empty(){entry.index.to_string()}else{format!("{path}/{}",entry.index)};
        let head=archive.head(entry,64);let kind=if head.get(16..21)==Some(b"0DRPz"){"meta7a"}else{rpf9::reader::sniff_ext(&head)};
        let mut row=json!({"archive":root,"entry":id,"kind":kind,"stored_bytes":entry.size,"declared_bytes":entry.decoded_size,"name_hash":entry.name_hash});
        if kind=="rpf"{
            let raw=if !entry.is_zlib(archive.data()) {
                let at=entry.offset as usize;let len=entry.raw_len()as usize;
                archive.data().get(at..at+len).context("nested archive extent differs")?
            }else{&[]};
            let result=if !raw.is_empty(){walk(raw,crypto,root,&id,depth+1,output,rows,blockers)}
                else if entry.decoded_size.unwrap_or(entry.size)<=512<<20{
                    archive.read_entry(entry).and_then(|raw|walk(&raw,crypto,root,&id,depth+1,output,rows,blockers))
                }else{Err(anyhow::anyhow!("compressed nested archive exceeds bounded decode; a streaming decoder is required"))};
            if let Err(error)=result{blockers.push(format!("{root}:{id}: {error}"));row["error"]=error.to_string().into();}
        }else if ["psin","meta7a"].contains(&kind) ||
            (["rbf","xml"].contains(&kind)&&["common.rpf","data.rpf","script.rpf","packs.rpf"].contains(&root)){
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
                                CATALOG_SCHEMAS.iter().any(|h|m.structs.contains_key(h)).then(||json!({"root":m.root_block().and_then(|(h,o)|m.object(h,o,0)),"schema":m.schema()}))
                            })
                        }else{None};
                        row["metadata_examined"]=true.into();row["catalog_family"]=decoded.is_some().into();
                        if decoded.is_some()||text_bank||["rbf","xml"].contains(&kind){fs::write(output.join(&name),&raw)?;row["payload"]=name.clone().into();}
                        if let Some(mut decoded)=decoded{
                            if decoded.get("root").is_some_and(|v|!v.is_null()){if let Some(object)=decoded.as_object_mut(){object.remove("objects");}}
                            let typed=format!("{name}.json");fs::write(output.join(&typed),serde_json::to_vec(&decoded)?)?;row["typed"]=typed.into();
                        }}
                    Err(error)=>{blockers.push(format!("{root}:{id}: {error}"));row["error"]=error.to_string().into();}
                }
            }
        }
        rows.push(row);
    }
    Ok(())
}

fn run(request:&Path, destination:&Path)->Result<bool> {
    let request:Value=serde_json::from_slice(&fs::read(request)?)?;
    if request["schema"]!="ProjectMandy.CatalogPreparationRequest"||request["version"]!=1{bail!("unsupported preparation request");}
    let root=PathBuf::from(request["game_directory"].as_str().context("installation path missing")?);
    let archives=request["installation"]["archives"].as_array().context("archive inventory missing")?;
    let proof=archives.iter().filter_map(|v|v["bytes"].as_u64().map(|n|(n,v))).filter(|(n,_)|*n>64&&*n<=1<<20).min_by_key(|(n,_)|*n).context("no small directory proof archive found")?.1;
    let proof_path=root.join(safe_relative(proof["path"].as_str().context("archive path missing")?)?);
    let exe=fs::read(root.join("game_scarlett_master.exe"))?;let crypto=local_crypto(&exe,&fs::read(proof_path)?)?;
    let parent=destination.parent().context("output directory missing")?;let payloads=parent.join("metadata");fs::create_dir(&payloads)?;
    let mut rows=Vec::new();let mut blockers=Vec::new();
    for value in archives{
        let relative=value["path"].as_str().context("archive path missing")?;let path=root.join(safe_relative(relative)?);
        let file=File::open(path)?;
        // Read-only file mapping; the file and map outlive every borrowed row.
        let map=unsafe{memmap2::MmapOptions::new().map(&file)?};
        println!("LARP_PROGRESS Indexing installed metadata: {relative}");
        std::io::stdout().flush()?;
        if let Err(error)=walk(&map,&crypto,relative,"",0,&payloads,&mut rows,&mut blockers){blockers.push(format!("{relative}: {error}"));}
    }
    fs::write(parent.join("archive-inventory.private.json"),serde_json::to_vec(&rows)?)?;
    // A complete byte inventory is not a completed item mapper. Keep this
    // explicit until all domain definitions/localization links are decoded.
    blockers.push("Typed item-definition, category/body and application relationship resolver has not completed all three domains".into());
    let report=json!({"schema":"ProjectMandy.InstallationCatalog","version":1,"status":"blocked",
        "title_sha256":request["installation"]["title_sha256"],"locale":request["locale"],"generation":request["generation"],
        "coverage_complete":false,"archive_inventory_complete":blockers.len()==1,"archive_entries":rows.len(),
        "domains":{"wardrobe":{"discovered":0,"resolved":0,"non_player":0,"unresolved":0},"weapons":{"discovered":0,"resolved":0,"non_player":0,"unresolved":0},"vehicles":{"discovered":0,"resolved":0,"non_player":0,"unresolved":0}},
        "items":[],"blockers":blockers,"source_reader":{"donor":"nineforge0/forge9","revision":"4381033b41de3bcddb2ef2c267ceaa14a5ccf5e6","dictionary_included":false}});
    fs::write(destination,serde_json::to_vec(&report)?)?;Ok(false)
}

fn main(){
    let mut args=std::env::args().skip(1);let mut request=None;let mut output=None;
    while let Some(arg)=args.next(){match arg.as_str(){"--request"=>request=args.next().map(PathBuf::from),"--output"=>output=args.next().map(PathBuf::from),_=>{eprintln!("unsupported argument");std::process::exit(2);}}}
    let result=request.zip(output).context("--request and --output are required").and_then(|(r,o)|run(&r,&o));
    match result{Ok(true)=>{},Ok(false)=>std::process::exit(3),Err(error)=>{eprintln!("Catalog preparation blocked: {error:#}");std::process::exit(2);}}
}
