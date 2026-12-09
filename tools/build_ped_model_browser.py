"""Prepare a private named ped browser from qualified definitions and local metadata."""
import argparse,hashlib,json,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'python'))
from projectmandy_catalog.ped_names import browser,table_references
from pm_runtime import private_output,write_json

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--ledger',type=Path,required=True);p.add_argument('--names',type=Path,required=True);p.add_argument('--out',type=Path,required=True);p.add_argument('--report',type=Path,required=True);p.add_argument('--include-unresolved',action='store_true',help='Opt-in experimental exact registered/installed ped identities without names; not playability proof');a=p.parse_args()
    out=private_output(a.out);report=private_output(a.report)
    if a.ledger.stat().st_size>32<<20:raise ValueError('Ped ledger exceeds32MiB')
    data=a.names.read_bytes();refs=table_references(data.decode('utf-8-sig'),dict(path=str(a.names.resolve()),sha256=hashlib.sha256(data).hexdigest()))
    models,coverage=browser(json.loads(a.ledger.read_text(encoding='utf-8-sig')),refs,include_unresolved=a.include_unresolved);coverage['ledger_sha256']=hashlib.sha256(a.ledger.read_bytes()).hexdigest()
    write_json(out,models);write_json(report,coverage)
    print(json.dumps(dict(user_models=dict(path=str(out),sha256=hashlib.sha256(out.read_bytes()).hexdigest()),report=str(report),named=coverage['named'],unresolved=coverage['unresolved'],recovered_data_bundled=False)))
if __name__=='__main__':main()
