"""Private-profile bridge for the native launcher; no game data is shipped.
Uses the configured ProjectMandy helper's existing validation/injection path.
"""
import argparse, hashlib, json, os, pathlib, re, subprocess, sys

REPLACEMENT_TARGET="PROJECT_MANDY_REPLACEMENT_TARGET"
REPLACEMENT_PROFILE="PROJECT_MANDY_REPLACEMENT_PROFILE"
REPLACEMENT_START="PROJECT_MANDY_REPLACEMENT_AUTOSTART"
REPLACEMENT_REDIRECT="PROJECT_MANDY_REPLACEMENT_REDIRECT"
ADDON_OVERRIDES=frozenset((REPLACEMENT_TARGET,REPLACEMENT_PROFILE,
    REPLACEMENT_START,REPLACEMENT_REDIRECT,"PROJECT_MANDY_EXPERIMENTAL"))

def replacement_settings(profile,native,explicit,output,stage=False):
    """Only explicit character choices create new startup authorization."""
    addon=explicit & ADDON_OVERRIDES
    if not addon:return
    if REPLACEMENT_TARGET not in explicit:
        raise ValueError("Choose a replacement target before overriding addon controls")
    target=native[REPLACEMENT_TARGET]
    if target not in ("off","mandy","vicki"):raise ValueError("Unknown replacement target")
    for key in (REPLACEMENT_START,REPLACEMENT_REDIRECT):
        if key in explicit and native[key] not in ("0","1"):raise ValueError("Invalid replacement boolean")
    start=native.get(REPLACEMENT_START,"0") if REPLACEMENT_START in explicit else "0"
    redirect=native.get(REPLACEMENT_REDIRECT,"0") if REPLACEMENT_REDIRECT in explicit else "0"
    if target=="off":start=redirect="0"
    if redirect=="1" and start!="1":raise ValueError("Model redirection requires explicit startup application")
    if start=="1" and ("PROJECT_MANDY_EXPERIMENTAL" not in explicit or native.get("PROJECT_MANDY_EXPERIMENTAL")!="1"):
        raise ValueError("Startup replacement requires explicit experimental consent")
    if "PROJECT_MANDY_EXPERIMENTAL" in explicit and native["PROJECT_MANDY_EXPERIMENTAL"]!="1":
        raise ValueError("Explicit replacement experimental consent must be1")
    native[REPLACEMENT_START]=start;native[REPLACEMENT_REDIRECT]=redirect
    path=native.get(REPLACEMENT_PROFILE,"")
    if target=="off" or not path:return
    source=pathlib.Path(path)
    if not source.is_absolute() or not source.is_file():raise ValueError("Replacement profile must be an existing absolute private file")
    raw=source.read_bytes()
    if len(raw)>65536:raise ValueError("Replacement profile exceeds the bounded addon transport")
    value=json.loads(raw.decode("utf-8-sig"))
    if not isinstance(value,dict) or not isinstance(value.get("profiles"),dict):raise ValueError("Replacement profile has no character table")
    entry=value["profiles"].get(target)
    if type(value.get("version")) is not int or value["version"]!=1 or type(value.get("game_build")) is not int or not 0<value["game_build"]<=2**32-1 or not isinstance(entry,dict):
        raise ValueError("Replacement profile has no build-bound selected character")
    for key,maximum in (("model",2**64-1),("model_name",2**32-1),("outfit",2**32-1)):
        text=entry.get(key)
        if not isinstance(text,str) or not re.fullmatch(r"0x[0-9a-fA-F]+|[0-9]+",text):raise ValueError("Replacement identities must be integer strings")
        try:number=int(text,16 if text.startswith("0x") else 10)
        except ValueError:raise ValueError("Invalid replacement identity") from None
        if not 0<number<=maximum:raise ValueError("Replacement identity is out of range")
    label=entry.get("label","")
    if not isinstance(label,str) or not 0<len(label.encode("utf-8"))<=48 or any(ord(c)<32 for c in label):raise ValueError("Invalid replacement label")
    digest=hashlib.sha256(raw).hexdigest();destination=source.resolve()
    if stage:
        destination=output.parent/"replacement-profiles"/(digest+".private.json")
        destination.parent.mkdir(parents=True,exist_ok=True)
        if destination.exists() and destination.read_bytes()!=raw:raise ValueError("Staged replacement profile identity collision")
        pending=destination.with_suffix(".tmp");pending.write_bytes(raw);os.replace(pending,destination)
    native[REPLACEMENT_PROFILE]=str(destination)
    profile["replacement_profile_receipt"]={"version":1,"source":str(source.resolve()),"path":str(destination),"sha256":digest,"staged":bool(stage),"target":target,"game_build":value["game_build"]}

def profile_environment(native, inherited=None):
    """Profile switches are authoritative; retain only unrelated host settings.

    In particular, an inherited experimental shader switch absent from the
    profile must not silently change preload or launch cache identity.
    """
    prefixes=("VICTORY_","SHVI_","PROJECT_MANDY_","PROJECTMANDY_","DARNER_","DARMER_","LARP_")
    inherited=os.environ if inherited is None else inherited
    env={k:v for k,v in inherited.items() if not k.upper().startswith(prefixes)}
    env.update(native)
    # Migration may map the old driver library. Keep that lifetime confined
    # to the preload child so gameplay can use individual blobs alone.
    env.pop("PROJECTMANDY_PSO_BLOB_SEED_LIBRARY",None)
    return env

def preload_environment(native, inherited=None):
    env=profile_environment(native,inherited)
    env["PROJECTMANDY_PROFILE_PRELOAD"]="1"
    # PSO objects must be retained by the following gameplay process; the
    # offline cache export must not enter that process's first-draw barrier.
    env["PROJECTMANDY_PSO_KEEP_USED"]="0"
    if env.get("PROJECTMANDY_PSO_BLOBS","").strip()=="1":
        env["PROJECTMANDY_PSO_BLOB_SEED_LIBRARY"]="1"
    return env

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--profile",required=True);p.add_argument("--helper",required=True)
    p.add_argument("--runtime",required=True);p.add_argument("--output",required=True)
    p.add_argument("--game",default="");p.add_argument("--console",default="")
    p.add_argument("--env",action="append",default=[])
    p.add_argument("--preload",action="store_true");p.add_argument("--preload-only",action="store_true")
    p.add_argument("--preload-scope",choices=("used","all"),default="all")
    p.add_argument("--stage-replacement-profile",action="store_true")
    a=p.parse_args();profile=json.loads(pathlib.Path(a.profile).read_text(encoding="utf-8-sig"))
    command=list(profile["command"])
    if not command or pathlib.Path(command[0]).resolve()!=pathlib.Path(a.runtime).resolve():
        raise ValueError("Addon profile targets a different runtime. Qualify/update that profile before launching this build.")
    if hashlib.sha256(pathlib.Path(a.runtime).read_bytes()).hexdigest()!=profile["app_sha256"]:
        raise ValueError("Runtime differs from the qualified addon profile; update the profile first.")
    native=dict(profile["native_environment"])
    native.pop("PROJECTMANDY_PSO_BLOB_SEED_LIBRARY",None)
    explicit=set()
    for pair in a.env:
        k,sep,v=pair.partition("=")
        if not sep or (not k.startswith("VICTORY_") and k not in ADDON_OVERRIDES):raise ValueError("Invalid explicit setting")
        native[k]=v;explicit.add(k)
    out=pathlib.Path(a.output).resolve()
    if out==pathlib.Path(a.profile).resolve():raise ValueError("Derived output must not overwrite the source profile")
    replacement_settings(profile,native,explicit,out,a.stage_replacement_profile)
    if a.game:
        game=pathlib.Path(a.game).resolve()
        if not game.is_file():raise ValueError("Game executable was not found")
        # Replace only the executable passed to run/play, never an arbitrary argument.
        if len(command)<3 or command[1] not in ("run","play"):raise ValueError("Unsupported addon profile command")
        command[2]=str(game);profile["game_dir"]=str(game.parent);native["VICTORY_GAME_DIR"]=str(game.parent)
    else:
        if len(command)<3:raise ValueError("Addon profile has no game executable")
        game=pathlib.Path(command[2]).resolve()
    old_console=(command[command.index("--console")+1] if "--console" in command
                 else native.get("VICTORY_MENU_CONSOLE","series-x"))
    if a.console:
        if a.console not in ("series-s","series-x"):raise ValueError("Unknown console profile")
        if a.console != old_console:
            # Platform-specific render/output geometry must be recalculated for
            # the newly selected console. Preserve only explicit new UI choices.
            geometry=("VICTORY_NATIVE_1440P","VICTORY_RENDER_1080P","VICTORY_NATIVE_SIZE",
                      "VICTORY_NATIVE_WIDE","VICTORY_OUTPUT","VICTORY_DISPLAY_MODE",
                      "VICTORY_MENU_RES","VICTORY_MENU_S_RES")
            for key in geometry:
                if key not in explicit:native.pop(key,None)
        native["VICTORY_MENU_CONSOLE"]=a.console
        if "--console" in command:
            i=command.index("--console");command[i+1]=a.console
        elif command[1]=="run":command.extend(["--console",a.console])
        else:raise ValueError("Console override requires a qualified run profile")
    selected_console=a.console or (command[command.index("--console")+1] if "--console" in command else "series-x")
    output=native.get("VICTORY_OUTPUT","")
    if selected_console=="series-s" and output in ("2560x1440","3840x2160"):
        raise ValueError("Series S supports output up to1920x1080. Select Series X or keep the saved resolution.")
    profile["command"]=command;profile["native_environment"]=native
    out.parent.mkdir(parents=True,exist_ok=True)
    # The source profile and its hashes/seed/payloads remain unchanged.
    out.write_text(json.dumps(profile,indent=2)+"\n",encoding="utf-8")
    env=profile_environment(native)
    helper=pathlib.Path(a.helper)
    if not helper.is_file():raise ValueError("Configured addon launch helper does not exist; trainer launch was not bypassed.")
    argv=([sys.executable,str(helper)] if helper.suffix.lower()==".py" else [str(helper)])
    if a.preload or a.preload_only:
        print("Indexing supplied local trainer catalogs...",flush=True)
        code=subprocess.call(argv+["prepare-catalogs","--profile",str(out)],env=env)
        if code:return code
        preload_env=preload_environment(native)
        print("Preparing shaders and recorded pipelines with this profile's exact cache/settings...",flush=True)
        code=subprocess.call([a.runtime,"preload",str(game.parent),"--"+a.preload_scope],env=preload_env)
        if code:return code
    if a.preload_only:return 0
    addon_args=json.loads(os.environ.get("PROJECTMANDY_LAUNCH_HELPER_ARGS","[]"))
    if not isinstance(addon_args,list) or not all(isinstance(v,str) for v in addon_args):raise ValueError("Helper arguments must be a JSON string list")
    return subprocess.call(argv+["launch","--profile",str(out)]+addon_args,env=env)
if __name__=="__main__":
    try:sys.exit(main())
    except Exception as e:print("ProjectMandy launcher: "+str(e),file=sys.stderr,flush=True);sys.exit(1)
