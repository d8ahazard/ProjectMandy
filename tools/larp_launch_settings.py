"""Typed next-launch choices for the native LARP frontend.

These map to the actual LARP settings definitions, not legacy runtime flags.
No inherited environment or arbitrary key/value overrides are accepted.
"""
import copy,json,os,re,uuid
from pathlib import Path

def catalog():
    data=json.loads(Path(__file__).with_name('larp_settings_catalog.json').read_text(encoding='utf-8'))
    if data.get('version')!=1:raise ValueError('Unsupported graphics catalogue')
    return {row['key']:row for row in data['settings']}

def validate_graphics(values):
    if not isinstance(values,dict):raise ValueError('Graphics choices must be an object')
    known=catalog();result={}
    for key,value in values.items():
        if key not in known:raise ValueError('Unknown graphics option: '+str(key))
        if not isinstance(value,str):raise ValueError('Graphics choice must be text: '+key)
        value=value.strip()
        if not value or value.lower() in ('saved','keep saved'):continue
        if value!='default' and value not in known[key]['choices']:
            raise ValueError('Unsupported '+key+' choice: '+value)
        result[key]=value
    return result

def validate_performance(values):
    if not isinstance(values,dict):raise ValueError('Performance choices must be an object')
    result={}
    for key,value in values.items():
        if key in ('stream_budget_mb','card_budget_mb','host_ram_floor_mb'):
            lo,hi=(0,1<<26) if key=='host_ram_floor_mb' else (1,1<<20)
            if type(value) is not int or not lo<=value<=hi:raise ValueError('Invalid '+key+' memory limit')
        elif key=='cores':
            if value not in ('fast','title','free'):raise ValueError('Unsupported CPU placement')
        elif key=='texture_at_cache':
            if value not in ('off','on'):raise ValueError('Unsupported texture cache choice')
        else:raise ValueError('Unknown performance option: '+str(key))
        result[key]=value
    return result

CHOICES={
    'console':('series-s','series-x'),
    'resolution':('1280x720','1664x936','1920x1080','2560x1440','3440x1440','3840x2160','5120x1440'),
    'dlss':('off','dlaa','ultra_quality','quality','balanced','performance','ultra_performance'),
    'framegen':('off','2x','3x','4x'),
    'input':('auto','mnk','pad'),
    'prompts':('auto','keys','xbox','playstation'),
    'frame_rate':('30','40','60'),
    'frame_generator':('dlss','fsr','xess'),
    'character':('off','mandy','vicki'),
}
ENV={
    'resolution':'LARP_RESOLUTION','framegen':'LARP_FRAME_GENERATION',
    'input':'LARP_CONTROLS','prompts':'LARP_PROMPTS','frame_rate':'LARP_FRAME_RATE',
    'frame_generator':'LARP_FRAME_GENERATOR',
}
SCALES={'dlaa':'1','ultra_quality':'0.77','quality':'0.6666666666666666',
        'balanced':'0.58','performance':'0.5','ultra_performance':'0.3333333333333333'}

def validate(settings):
    if not isinstance(settings,dict):raise ValueError('Launcher settings must be a JSON object')
    unknown=set(settings)-set(CHOICES)-{'game','graphics','performance'}
    if unknown:raise ValueError('Unsupported LARP launcher settings: '+', '.join(sorted(unknown)))
    result={}
    for key,value in settings.items():
        if key=='graphics':result[key]=validate_graphics(value);continue
        if key=='performance':result[key]=validate_performance(value);continue
        if not isinstance(value,str):raise ValueError('Launcher '+key+' must be a string')
        value=value.strip()
        if not value or value.lower() in ('saved','keep saved','default'):continue
        if key=='game':
            path=Path(value).resolve()
            if path.is_dir():path=path/'game_scarlett_master.exe'
            if not path.is_file() or path.name.lower()!='game_scarlett_master.exe':
                raise ValueError('Game folder must contain game_scarlett_master.exe')
            result[key]=str(path.parent)
        else:
            value=value.lower()
            if value not in CHOICES[key]:raise ValueError('Unsupported '+key+' choice: '+value)
            result[key]=value
    # A single effective choice is required. The UI shares one model between
    # common selectors and the full catalogue; older callers cannot silently
    # override a contradictory advanced choice with an environment variable.
    graphics=result.get('graphics',{})
    if graphics.get('menu_key') == graphics.get('panel_key') == 'f1':
        raise ValueError('Settings and performance cannot both use F1')
    overlaps={'resolution':('resolution',),'dlss':('upscaler','upscaler_mode'),
              'framegen':('frame_generation',),'frame_rate':('frame_rate',),
              'frame_generator':('frame_generator',)}
    for key,names in overlaps.items():
        if key in result and any(name in graphics for name in names):
            raise ValueError('Choose '+key+' once: common control or graphics catalogue')
    return result

def environment(settings):
    settings=validate(settings)
    result={ENV[k]:v for k,v in settings.items() if k in ENV}
    # OutputSize is launch-only in Continued. An INI assignment is ignored.
    size=settings.get('graphics',{}).get('resolution')
    if size and size!='default':result['LARP_RESOLUTION']=size
    mode=settings.get('dlss')
    if mode:
        result['LARP_UPSCALER']='off' if mode=='off' else 'dlss'
        if mode!='off':result['LARP_UPSCALER_SCALE']=SCALES[mode]
    performance=settings.get('performance',{})
    for key,variable in (('cores','LARP_CORES'),('host_ram_floor_mb','LARP_HOST_RAM_FLOOR_MB')):
        if key in performance:result[variable]=str(performance[key])
    if 'texture_at_cache' in performance:
        result['LARP_TEXTURE_AT_CACHE']='1' if performance['texture_at_cache']=='on' else '0'
    return result

def arguments(settings):
    values=validate(settings);result=[]
    if 'console' in values:result.extend(['--console',values['console']])
    for key,flag in (('stream_budget_mb','--stream-budget'),('card_budget_mb','--card-budget')):
        if key in values.get('performance',{}):result.extend([flag,str(values['performance'][key])])
    return result

def ini_choices(text,graphics):
    """Change explicit catalogue choices, retaining unrelated lines/comments."""
    known=catalog();lines=text.lstrip('\ufeff').splitlines()
    for key,value in validate_graphics(graphics).items():
        if key=='resolution':continue
        match=None
        for index,line in enumerate(lines):
            if line.lstrip().startswith((';','#','[')):continue
            left,sep,_=line.partition('=')
            if sep and left.strip()==key:match=index
        replacement=key+' = '+value
        if match is not None:
            old=lines[match].partition('=')[2]
            comment=re.search(r'[;#].*',old)
            lines[match]=replacement+(' '+comment.group() if comment else '')
            continue
        section='['+known[key]['section']+']'
        start=next((i for i,line in enumerate(lines) if line.strip()==section),None)
        if start is None:lines.extend(['',section,replacement])
        else:
            end=next((i for i in range(start+1,len(lines)) if lines[i].lstrip().startswith('[')),len(lines))
            lines.insert(end,replacement)
    return '\n'.join(lines)+'\n'

def ensure_settings(profile):
    """Initialize only a portable title's settings using its actual manifest ID."""
    data=Path(profile['data']).resolve();files=sorted(data.glob('*/settings.ini'))
    if files or profile.get('initialize_graphics_from_manifest')is not True:return files
    import xml.etree.ElementTree as ET
    manifest=Path(profile['game'])/'MicrosoftGame.config'
    if not manifest.is_file() or manifest.is_symlink() or not 0<manifest.stat().st_size<=4*1024*1024:
        raise ValueError('The selected game folder needs its MicrosoftGame.config to initialize settings')
    raw=manifest.read_bytes()
    if b'<!DOCTYPE' in raw.upper() or b'<!ENTITY' in raw.upper():raise ValueError('Unsupported game manifest entity declarations')
    try:
        root=ET.fromstring(raw);text=root.findtext('TitleId','').strip()
        if root.tag!='Game' or not re.fullmatch(r'[0-9a-fA-F]{1,8}',text):raise ValueError('Game manifest has no valid title ID')
        title_id=int(text,16)
        if not title_id:raise ValueError('Game manifest has no valid title ID')
    except ET.ParseError as error:raise ValueError('The game manifest could not be read') from error
    path=data/f'{title_id:08X}'/'settings.ini'
    if path.parent.is_symlink() or data not in path.resolve().parents:raise ValueError('Initial settings path is outside private game data')
    path.parent.mkdir(parents=True,exist_ok=True)
    try:
        with path.open('x',encoding='utf-8') as stream:stream.write('; ProjectMandy settings; unspecified options use the runtime defaults.\n')
    except FileExistsError:pass # A concurrent initializer owns the existing file.
    return [path]


def apply_graphics(profile):
    """Apply selections only to existing private settings, never save payloads."""
    graphics=validate(profile.get('launcher_settings',{})).get('graphics',{})
    if not graphics:return []
    data=Path(profile['data']).resolve();files=ensure_settings(profile)
    if not files or len(files)>128:raise ValueError('Prepared LARP profile must contain its settings.ini')
    graphics.pop('resolution',None)
    if not graphics:return []
    pending=[]
    for path in files:
        if path.is_symlink() or data not in path.resolve().parents or path.stat().st_size>1024*1024:
            raise ValueError('Settings path or size is invalid')
        before=path.read_bytes();after=ini_choices(before.decode('utf-8-sig'),graphics).encode('utf-8')
        pending.append((path,before,after))
    for path,before,after in pending:
        if path.read_bytes()!=before:raise ValueError('Settings changed while preparing launch')
        temporary=path.with_name(path.name+'.'+uuid.uuid4().hex+'.tmp')
        try:temporary.write_bytes(after);os.replace(temporary,path)
        finally:
            if temporary.exists():temporary.unlink()
    return [{'path':str(path),'keys':list(graphics)} for path,_,_ in pending]

def derive(profile,settings):
    """Return a separate profile; retain private inputs, saves and cache paths."""
    selected=validate(settings)
    result=copy.deepcopy(profile)
    result['launcher_settings']=selected
    result['settings_policy']='user'
    if 'game' in selected:result['game']=selected['game']
    result['settings_owner']='User choices in ProjectMandy; supported saved F10 settings retained'
    return result

def description(settings):
    values=validate(settings)
    labels={'console':'Profile','resolution':'Output','dlss':'DLSS','framegen':'Frame generation',
            'input':'Input','prompts':'Prompts','frame_rate':'Native cap','frame_generator':'Generator','character':'Lucia appearance'}
    parts=[labels[k]+': '+v for k,v in values.items() if k in labels]
    if values.get('graphics'):parts.append(str(len(values['graphics']))+' graphics selections')
    if values.get('performance'):parts.append(str(len(values['performance']))+' performance selections')
    return '; '.join(parts) or 'Saved LARP settings'
