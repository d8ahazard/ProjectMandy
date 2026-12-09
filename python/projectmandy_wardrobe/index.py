"""Original private, prelaunch display index. This grants no native authority."""
from __future__ import annotations
import hashlib, json, os, sqlite3, uuid, time
from pathlib import Path
from contextlib import closing,contextmanager
from .paths import private_output_path

VERSION=1

@contextmanager
def index_lock(path):
    """Serialize builders of the same identity; never expose a partial DB."""
    if os.name=='nt':
        import msvcrt
        take=lambda f:msvcrt.locking(f.fileno(),msvcrt.LK_NBLCK,1)
        release=lambda f:msvcrt.locking(f.fileno(),msvcrt.LK_UNLCK,1)
    else:
        import fcntl
        take=lambda f:fcntl.flock(f.fileno(),fcntl.LOCK_EX|fcntl.LOCK_NB)
        release=lambda f:fcntl.flock(f.fileno(),fcntl.LOCK_UN)
    with Path(str(path)+'.lock').open('a+b') as file:
        file.seek(0,2)
        if not file.tell():file.write(b'\0');file.flush()
        deadline=time.monotonic()+30
        while True:
            try:file.seek(0);take(file);break
            except OSError:
                if time.monotonic()>=deadline:raise TimeoutError('Catalog preparation is already running')
                time.sleep(.05)
        try:yield
        finally:file.seek(0);release(file)

def inspect(path,digest):
    with closing(sqlite3.connect(Path(path).as_uri()+'?mode=ro',uri=True)) as db:
        if db.execute('PRAGMA quick_check').fetchone()!=('ok',):raise ValueError('Private catalog index failed its integrity check')
        receipt=json.loads(db.execute("SELECT value FROM meta WHERE key='receipt'").fetchone()[0])
        if receipt.get('fingerprint')!=digest:raise ValueError('Private catalog index identity differs')
        return db.execute('SELECT count(*) FROM item').fetchone()[0]

def fingerprint(context):
    rows=[]
    for name in [*context.get('catalog_inputs',[]),*([context['label_input']] if context.get('label_input') else []),*([context['installation_catalog']] if context.get('installation_catalog') else [])]:
        path=Path(name).resolve();raw=path.read_bytes()
        if len(raw)>(128<<20 if str(name)==str(context.get('installation_catalog')) else 16<<20):raise ValueError('Private catalog input exceeds its bound')
        rows.append({'path':str(path),'size':len(raw),'sha256':hashlib.sha256(raw).hexdigest()})
    engine=Path(__file__).with_name('service.py').read_bytes()
    stamp={'catalog_mode':context.get('catalog_mode','installation'),'qualification_session':context.get('qualification_session')is True,'disposable_data':context.get('disposable_data')is True,'version':VERSION,'game_identity':context.get('game_identity',{}),'inputs':rows,'service_sha256':hashlib.sha256(engine).hexdigest(),'index_sha256':hashlib.sha256(Path(__file__).read_bytes()).hexdigest()}
    if context.get('installation_catalog'):stamp['installation_mapper_sha256']=hashlib.sha256(Path(__file__).with_name('installation.py').read_bytes()).hexdigest()
    identity=dict(stamp,inputs=[{'size':row['size'],'sha256':row['sha256']} for row in rows])
    return hashlib.sha256(json.dumps(identity,sort_keys=True).encode()).hexdigest(),stamp

def prepare(context,directory):
    from .service import query
    if not context.get('catalog_inputs') and not context.get('installation_catalog'):
        context=dict(context)
        for key in ('catalog_index','catalog_index_fingerprint','catalog_item_count'):context.pop(key,None)
        return context,None
    directory=private_output_path(directory,Path(__file__).resolve().parents[2])
    digest,receipt=fingerprint(context)
    directory.mkdir(parents=True,exist_ok=True)
    destination=directory/(digest+'.sqlite3')
    reused=False
    with index_lock(destination):
        if destination.is_file():
            try:count=inspect(destination,digest);reused=True
            except (ValueError,sqlite3.Error,TypeError,KeyError):
                # Preserve corrupt/obsolete input for inspection, never delete it.
                os.replace(destination,destination.with_name(destination.name+'.invalid-'+uuid.uuid4().hex))
        if not reused:
            result=query(dict(context,op='catalog',source='full_compatible_catalog',body='current',_index_build=True))
            if fingerprint(context)[0]!=digest:raise ValueError('Catalog inputs changed while preparing the index')
            items=result.pop('items');pending=destination.with_name(destination.name+'.'+uuid.uuid4().hex+'.tmp')
            try:
                with closing(sqlite3.connect(pending)) as db:
                    db.executescript('CREATE TABLE meta(key TEXT PRIMARY KEY,value TEXT NOT NULL);CREATE TABLE item(seq INTEGER PRIMARY KEY,id TEXT UNIQUE NOT NULL,category TEXT NOT NULL,body TEXT NOT NULL,native_key TEXT,state TEXT,value TEXT NOT NULL);CREATE INDEX by_category ON item(category,seq);CREATE INDEX by_body ON item(body,seq);CREATE INDEX by_variant ON item(native_key,state);')
                    db.execute('INSERT INTO meta VALUES(?,?)',('response',json.dumps(result,separators=(',',':'))))
                    db.execute('INSERT INTO meta VALUES(?,?)',('receipt',json.dumps(dict(receipt,fingerprint=digest),separators=(',',':'))))
                    db.executemany('INSERT INTO item VALUES(?,?,?,?,?,?,?)',[(i,row['id'],row['category'],row.get('body','unknown'),row.get('key'),row.get('state'),json.dumps(row,separators=(',',':'))) for i,row in enumerate(items)])
                    db.commit()
                count=inspect(pending,digest);os.replace(pending,destination)
            finally:
                if pending.exists():pending.unlink()
    updated=dict(context,catalog_index=str(destination),catalog_index_fingerprint=digest,catalog_item_count=count)
    return updated,dict(receipt,fingerprint=digest,path=str(destination),sha256=hashlib.sha256(destination.read_bytes()).hexdigest(),reused=reused,item_count=count,catalog_complete=False)

def query(request):
    from .service import REPLY_BUDGET_BYTES
    path=Path(request['catalog_index'])
    if not path.is_absolute() or not path.is_file():raise ValueError('Private catalog index unavailable')
    offset=request.get('offset',0);limit=request.get('limit',50)
    if type(offset)is not int or type(limit)is not int or offset<0 or not 1<=limit<=50:raise ValueError('Invalid catalog index page')
    with closing(sqlite3.connect(path.as_uri()+'?mode=ro',uri=True)) as db:
        receipt=json.loads(db.execute("SELECT value FROM meta WHERE key='receipt'").fetchone()[0])
        if receipt['fingerprint']!=request.get('catalog_index_fingerprint'):raise ValueError('Private catalog index identity changed')
        result=json.loads(db.execute("SELECT value FROM meta WHERE key='response'").fetchone()[0])
        where=[];args=[]
        if request.get('category'):where.append('category=?');args.append(request['category'])
        body=request.get('body','current')
        if body!='current':where.append('body IN (?,?)');args.extend([body,'any'])
        clause=(' WHERE '+' AND '.join(where)) if where else ''
        total=db.execute('SELECT count(*) FROM item'+clause,args).fetchone()[0]
        rows=[json.loads(row[0]) for row in db.execute('SELECT value FROM item'+clause+' ORDER BY seq LIMIT ? OFFSET ?',args+[limit,offset])]
    result.update(items=rows,total=total,offset=offset,limit=limit,body=body,
        pagination={'offset':offset,'limit':limit,'total_items':total,'has_more':offset+len(rows)<total})
    if not total:
        # An exact read-only SQL query can establish an empty supplied-index
        # subset. This says nothing about ownership or complete game coverage.
        result['status']='verified_empty'
    # The original formatter already preserves ownership, provenance, fit and
    # partial-source labels. Never promote indexed metadata to native success.
    while len(json.dumps(result).encode())>REPLY_BUDGET_BYTES and len(rows)>1:
        rows.pop();result['limit']=len(rows);result['pagination'].update(limit=len(rows),has_more=offset+len(rows)<total)
    result['summary'][0]=f'{total} indexed choices; all supplied private catalogs indexed before launch.'
    if len(json.dumps(result).encode())>REPLY_BUDGET_BYTES:raise ValueError('Indexed wardrobe reply exceeds its bounded metadata envelope')
    return result
