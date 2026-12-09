import sys,tempfile,unittest,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from catalog_preparation import previous_broker_generation
class ResumeChecks(unittest.TestCase):
    def test_only_same_process_retains_generation(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'status.json';s={'pid':9,'identity':{'created':123,'image':'invented.exe'}}
            self.assertEqual(previous_broker_generation(p,s),0)
            p.write_text(json.dumps({**s,'broker':{'generation':4}}));self.assertEqual(previous_broker_generation(p,s),4)
            self.assertEqual(previous_broker_generation(p,{**s,'identity':{'created':124,'image':'invented.exe'}}),0)
            p.write_text(json.dumps({**s,'broker':{'generation':True}}));self.assertEqual(previous_broker_generation(p,s),0)
if __name__=='__main__':unittest.main()
