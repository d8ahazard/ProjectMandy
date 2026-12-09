"""Pure client protocol checks; no GUI or game is started."""
import importlib.util, pathlib, sys, unittest
from unittest.mock import patch
ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
import launcher_control as control

class ProtocolTests(unittest.TestCase):
    def receipt(self):
        return {'version':1,'transport':'tcp-loopback','pid':42,'created':123,
                'address':'127.0.0.1:23456','token':'not-printed'}
    def test_refuses_reused_pid(self):
        with patch.object(control,'read_json',return_value=self.receipt()), patch.object(control,'identity',return_value={'created':124}):
            with self.assertRaises(ValueError):control.call('unused','launch.start')
    def test_refuses_remote_endpoint(self):
        receipt=self.receipt();receipt['address']='192.0.2.1:1234'
        with patch.object(control,'read_json',return_value=receipt), patch.object(control,'identity',return_value={'created':123}):
            with self.assertRaises(ValueError):control.call('unused','status')
    def test_timeout_is_pending_and_never_retried(self):
        with patch.object(control,'read_json',return_value=self.receipt()), patch.object(control,'identity',return_value={'created':123}), patch.object(control.socket,'create_connection',side_effect=TimeoutError('late')) as connect:
            result=control.call('unused','launch.start',request_id='abc')
            self.assertEqual(result['state'],'pending');self.assertEqual(result['id'],'abc')
            self.assertEqual(connect.call_count,1);self.assertNotIn('token',result)
    def test_reserved_fields_cannot_override_authorization(self):
        with patch.object(control,'read_json',return_value=self.receipt()), patch.object(control,'identity',return_value={'created':123}):
            with self.assertRaises(ValueError):control.call('unused','status',{'token':'other'})

if __name__=='__main__':unittest.main()
