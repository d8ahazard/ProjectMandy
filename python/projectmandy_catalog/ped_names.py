"""Original optional local-name reader and display-only exact ped identity join.

No names/tables are embedded. Input metadata belongs to the local installation
or a separately supplied dependency. Generated output stays private.
"""
import re
from .model_names import model_key
from .ped_models import name_key

# Ordinary biological vocabulary, not a model catalogue, hashes or game data.
# Match whole name tokens: catfish is not a cat, dolphinfish is not a dolphin.
_TAXA = (
 ('Sharks', 'shark'),
 ('Marine mammals', 'dolphin whale porpoise manatee dugong seal walrus orca'),
 ('Fish', 'fish catfish dolphinfish barracuda bass bluegill carp chubsucker cobia damselfish drum eel gar grouper grunt herring hogfish jack lionfish mackerel parrotfish permit pickeral pickerel porgy ray sailfish snapper snook spadefish stingray sunfish swordfish tarpon tuna trout salmon'),
 ('Marine invertebrates', 'jellyfish octopus squid anemone'),
 ('Snakes', 'snake python cobra viper rattlesnake'),
 ('Reptiles', 'alligator caiman crocodile iguana monitor tortoise turtle lizard gecko'),
 ('Amphibians', 'frog toad salamander newt'),
 ('Crabs & crustaceans', 'crab lobster crayfish crawfish shrimp prawn'),
 ('Insects', 'insect fly mosquito butterfly moth bee wasp beetle ant dragonfly'),
 ('Birds', 'bird anhinga caracara cardinal chickadee chicken cockatoo cormorant crane crow dodo duck eagle egret falcon finch flamingo frigatebird gallinule gannet goose gull hawk heron ibis jay killdeer loon mockingbird oriole osprey owl parakeet parrot peafowl pelican pigeon robin sanderling sandpiper sparrow spoonbill stork swan tern turkey vulture woodpecker'),
 ('Dogs', 'dog'), ('Cats', 'cat'),
 ('Mammals', 'armadillo badger bat bear beaver boar bobcat cattle chimpanzee cougar coyote deer fox goat horse macaque monkey mouse muskrat nutria opossum otter panther pig rabbit raccoon rat sheep skunk squirrel tiger wolf'),
)
_CREATURE = re.compile(r'^cr[mbfraci]_', re.I)
_BREED_WORDS=set('labrador retriever french german american british australian belgian yorkshire standard border doberman bulldog shepherd shorthair longhair terrier pinscher poodle collie foxhound hound bull pit catahoula cur yellow crested double northern southern eastern western bald golden'.split())
_BREED_QUALIFIERS=set('labrador french german american british australian belgian yorkshire standard border doberman'.split())
# Ordinary species/adjective vocabulary for installed compound identifiers.
# No model identifiers, keys, extracted records or installation-specific aliases.
_BREED_WORDS.update('amber amazon atlantic beaked banded barn bellied big black blue bluefin bottlenose box breast breasted brown bull burmese capuchin coast cockaded common coral corn cottonmouth crowned cuban diamondback feral fin florida generic giant goliath gold gray great greater green gulf hammerhead headed head holstein horned house koi land legendary leopard littlehead long macaw malinois man moon moray mutated nine north oceanic of o orca pekin peregrine pit polar purple red redbreast redfin rhesus river rock round runaway scarlet scrub sea shell short shorthair shouldered shortbeaked snapping softshell south spotted spot sperm standard stone stray striped striped tail tailed thread tree tricolored two ufo abduction war white whitetailed wild yellow yellowfin yellowtail'.split())
_BREED_QUALIFIERS.update('atlantic big black blue brown burmese common cuban eastern florida giant great greater green gulf northern north oceanic red scarlet southern south spotted western white yellow'.split())
_BREED_WORDS.update('eagle herring manta spanish cottontail king python influencer rattle diamondback'.split())
_BREED_WORDS.update('alpine anhinga baltimore bedazzled bengal blow boxer canada carolina caspian chihuahua cubalaya feral gopher glossy holstein humpback indian laughing leghorn magnificent maltese monk mottled nile nurse orchard polar rhesus rock roseate rottweiler runaway spectacled trumpeter turkey virginia whooping'.split())
_BREED_QUALIFIERS.update('rock spot influencer'.split())
_BODY_PARTS=set('banded beaked bellied breasted cockaded crowned fin headed horned nosed shouldered tailed'.split())
_COLORS=set('black blue brown gold gray green purple red scarlet white yellow'.split())

def _category(category,animal_type):
    if category in ('Dogs','Cats','Marine mammals','Mammals'):
        sub=category if category!='Mammals'else'Other mammals'
        return 'Animals / Mammals / '+sub
    if category=='Snakes':return 'Animals / Reptiles / Snakes'
    if category=='Reptiles':
        sub='Crocodilians'if animal_type in('alligator','caiman','crocodile')else'Turtles and tortoises'if animal_type in('turtle','tortoise')else'Lizards'
        return 'Animals / Reptiles / '+sub
    if category=='Sharks':return 'Animals / Fish / Sharks'
    if category=='Fish':return 'Animals / Fish / Other fish'
    if category=='Crabs & crustaceans':return 'Animals / Invertebrates / Crustaceans'
    if category=='Marine invertebrates':return 'Animals / Invertebrates / Marine invertebrates'
    return 'Animals / '+category if category else'Animals / Special creatures'

def _breed_words(value):
    """Split ordinary compound words, without model names or identity tables."""
    parts=_words(value).split()
    result=[]
    for part in parts:
        word=part.lower();best={len(word):[]}
        for at in range(len(word)-1,-1,-1):
            options=[[word[at:end]]+best[end]for end in range(at+1,len(word)+1)if end in best and word[at:end]in _BREED_WORDS]
            if options:best[at]=min(options,key=lambda x:(len(x),tuple(-len(v)for v in x)))
        result.extend(best.get(0,[part]))
    lowered=[p.lower()for p in result]
    if len(result)>2 and lowered[-1]in _COLORS and lowered[-2]in _COLORS:
        result=result[-2:-1]+['and']+result[-1:]+result[:-2]
    elif len(result)>2 and lowered[-1]in _BODY_PARTS and lowered[-2]in _COLORS:
        result=result[-2:]+result[:-2]
    elif len(result)>1 and lowered[-1]in _BREED_QUALIFIERS:result=list(reversed(result))
    return ' '.join(result).title().replace(' And ',' and ')

def _common_name(value):
    # Conventional English compounds; these operate on words, never identities.
    for before,after in [('Gold Finch','Goldfinch'),('Amber Jack','Amberjack'),('King Snake','Kingsnake'),('Rattle Snake','Rattlesnake'),('Bull Frog','Bullfrog'),('Tree Green','Green Tree'),('Green Treegreen','Green Tree'),('Man O War','Man-of-war'),('Ufo Abduction','UFO Abduction')]:
        value=value.replace(before,after)
    return value

def _words(value):
    value=re.sub(r'([a-z])([A-Z])', r'\1 \2',value)
    return value.replace('_',' ').strip()

def animal_display(internal_name,species_name=None):
    """Display taxonomy/name suffixes only; never infer fit or playability."""
    parts=internal_name.split('_');creature=bool(_CREATURE.match(internal_name))
    # A normal human model can contain a surname such as Fox; only an explicit
    # creature naming form or installed species metadata enables this display.
    species_tokens=set(re.findall(r'[a-z]+',(species_name or '').lower()))-{'species'}
    species_tokens.discard('human')
    if not creature and not species_tokens:return dict(label=_words(internal_name).title(),category='Other models')
    animal_type=parts[1].casefold()if creature and len(parts)>1 else ''
    candidates={animal_type}if animal_type else species_tokens
    category=next((label for label,words in _TAXA if candidates.intersection(words.split())),None)
    category_basis='Whole model-type token'if category and animal_type else'Installed species tokens'if category else'Unclassified creature/species'
    if category is None and animal_type:
        category=next((label for label,words in _TAXA if species_tokens.intersection(words.split())),None)
        if category:category_basis='Installed species tokens'
    label_parts=parts[1:]if creature else parts[:]
    variant=label_parts.pop()if label_parts and re.fullmatch(r'[0-9]{1,3}',label_parts[-1])else None
    sex=label_parts.pop().upper()if label_parts and label_parts[-1].upper()in('M','F')else None
    stray=False
    if label_parts and label_parts[-1].lower().endswith('stray'):
        label_parts[-1]=label_parts[-1][:-5];stray=True
        if not label_parts[-1]:label_parts.pop()
    if creature and len(label_parts)>1:
        breed=' '.join(_breed_words(part)for part in label_parts[1:])
        if breed in('Generic','Standard'):breed=''
        noun=_words(label_parts[0]).title()
        name=breed if animal_type in('dog','cat')else' '.join(p for p in(breed,noun)if p)
        if breed.casefold()==noun.casefold():name=noun
        if animal_type=='parrot'and breed.endswith('Macaw'):name=breed
        if animal_type=='snake'and breed.endswith('Python'):name=breed
        if animal_type=='cat'and breed=='Feral':name='Feral Cat'
        if animal_type=='dog'and breed=='Carolina':name='Carolina Dog'
        if len(label_parts)==2 and animal_type not in('dog','cat'):
            descriptor=label_parts[1].lower()
            if descriptor.endswith('legendary')and 0<len(descriptor[:-9])<=4 and descriptor[:-9]not in _BREED_WORDS:
                name='Legendary '+noun+' ('+descriptor[:-9].upper()+')'
            elif len(breed.split())==1 and descriptor not in _BREED_WORDS:
                name=noun+' ('+(breed.upper()if len(breed)<=4 else breed)+')'
        name=_common_name(name)
    else:name=' '.join(_words(part).title()for part in label_parts)
    details=[]
    if stray:details.append('Stray')
    if sex:details.append('Male'if sex=='M'else'Female')
    if variant is not None:details.append('Variant '+variant)
    variant_parts=[]
    if stray:variant_parts.append('Stray')
    if sex:variant_parts.append('Male'if sex=='M'else'Female')
    if variant is not None and variant!='00':variant_parts.append('Variant '+variant)
    family_id='_'.join([parts[0]]+label_parts).casefold() if creature else ''
    return dict(family_id=family_id,family_label=name if family_id else '',
                variant_label=' / '.join(variant_parts)or'Default',
                label=name+(' ('+'; '.join(details)+')'if details else''),
                category=_category(category,animal_type)if creature or species_tokens else'Other models',
                name_type=animal_type or None,sex_token=sex,variant_token=variant,
                stray_token=stray,
                taxonomy_basis=category_basis,
                internal_name=internal_name,species_name=species_name)

def table_references(text,source):
    if not isinstance(text,str)or len(text)>16<<20:raise ValueError('Model name input exceeds16MiB')
    marker='kPedModels[] = {'
    if text.count(marker)!=1:raise ValueError('Expected one explicit ped model table')
    block=text.split(marker,1)[1].split('};',1)[0];out=[];seen=set()
    for line in block.splitlines():
        line=line.strip()
        if not line or line.startswith('//'):continue
        match=re.fullmatch(r'\{0x([0-9a-fA-F]{1,8})u,\s*0x([0-9a-fA-F]{1,16})ull,\s*"([A-Za-z0-9_]{1,128})",\s*(?:nullptr|"[^"]*"),\s*(?:nullptr|"[^"]*")\},?',line)
        if not match:raise ValueError('Unsupported explicit model table row')
        alias,key,name=match.groups();key=int(key,16)
        if key!=model_key(name)or int(alias,16)!=name_key(name):raise ValueError('Model name does not match its declared hashes')
        if key in seen:raise ValueError('Duplicate full model identity')
        seen.add(key);out.append(dict(model_key=f'0x{key:016X}',name32=f'0x{int(alias,16):08X}',internal_name=name,source=dict(source,field='kPedModels')))
    if not out or len(out)>4096:raise ValueError('Empty or oversized ped name table')
    return out

def browser(ledger,references,*,include_unresolved=False):
    if ledger.get('schema')!='ProjectMandy.PedModelLedger'or ledger.get('version')!=1:raise ValueError('Qualified ped definition ledger required')
    by_key={};models=[];accounted=[]
    for ref in references:
        key=int(ref['model_key'],0)
        if key!=model_key(ref['internal_name'])or int(ref['name32'],0)!=name_key(ref['internal_name']):raise ValueError('Name reference identity mismatch')
        by_key.setdefault(key,[]).append(ref)
    for item in ledger['items']:
        key=int(item['model_key'],0);refs=by_key.get(key,[]);names={r['internal_name'].lower()for r in refs}
        named=bool(item.get('registered')is True and item.get('model_type')==6 and item.get('definition_sources')and len(names)==1 and item.get('name32')and all(int(r['name32'],0)==int(item['name32'],0)for r in refs))
        row=dict(model_key=item['model_key'],display_resolved=named,mutation_authority=False)
        if named:
            name=sorted(r['internal_name']for r in refs)[0]
            display=animal_display(name,item.get('species_name'));category=display['category'];label=display['label']
            models.append(dict(kind='ped',key=f'0x{key:016X}',label=label,category=category,**{field:display[field]for field in('family_id','family_label','variant_label')if display.get(field)}))
            row.update(internal_name=name,category=category,display=display,name_sources=[r['source']for r in refs],definition_sources=item['definition_sources'],species_name=item.get('species_name'),label_basis='Exact full64 and32-bit alias match to registered installed ped; display only')
        else:
            row['reason']='No unique exact local name linked to the qualified registered/installed ped identity'
            if include_unresolved and item.get('registered')is True and item.get('model_type')==6 and item.get('definition_sources'):
                models.append(dict(kind='ped',key=f'0x{key:016X}',label=f'Unidentified model 0x{key:016X}',category='Unidentified models (experimental)'))
                row['experimental_candidate']=True
        accounted.append(row)
    models.sort(key=lambda r:(r['category'],r['label'],r['key']))
    named=sum(row['display_resolved']for row in accounted)
    return dict(schema='ProjectMandy.UserModels',version=1,models=models),dict(schema='ProjectMandy.PedNameCoverage',version=1,discovered=len(accounted),named=named,unresolved=len(accounted)-named,selectable_candidates=len(models),include_unresolved=include_unresolved,items=accounted,mutation_authority=False,playability_verified=False)


def enrich_user_models(document):
    """Upgrade legacy original-name rows during preparation, never in F4.

    Existing identities and typed fields are retained. A legacy label is used
    as an identifier only when its full-width hash agrees with the supplied key.
    Missing original strings are not reconstructed from readable display names.
    """
    output=dict(document);output['models']=[]
    for original in document.get('models',[]):
        row=dict(original)
        if row.get('kind')=='ped':
            identifier=row.get('name')
            if not identifier:
                candidate='_'.join(row.get('label','').split())
                if _CREATURE.match(candidate):identifier=candidate
            if not identifier and _CREATURE.match(row.get('family_id','')):
                # A previous display generation stripped sex/variant suffixes.
                # Reconstruct only candidates whose full-width identity agrees.
                family=row['family_id'];detail=row.get('variant_label','')+' '+row.get('label','')
                sex='F'if re.search(r'\bFemale\b',detail)else'M'if re.search(r'\bMale\b',detail)else''
                match=re.search(r'\bVariant\s+(\d{1,3})\b',detail);variant=match.group(1)if match else'00'
                if sex:
                    candidate=family+('stray'if re.search(r'\bStray\b',detail)else'')+'_'+sex+'_'+variant
                    if row.get('key')and model_key(candidate)==int(row['key'],0):identifier=candidate
            if identifier and _CREATURE.match(identifier):
                key=row.get('key')
                if key is None or model_key(identifier)==int(key,0):
                    display=animal_display(identifier)
                    row.update({field:display[field]for field in ('label','category','family_id','family_label','variant_label')})
        output['models'].append(row)
    return output
