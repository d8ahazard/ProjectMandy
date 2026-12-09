import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from project_mandy import profile_native_environment


class LaunchEnvironmentChecks(unittest.TestCase):
    def test_readonly_save_capture_destination_survives_frame_capture_rebinding(self):
        folder = 'D:/Private/ProjectMandy/save-captures'
        self.assertEqual(profile_native_environment({
            'VICTORY_SAVE_CAPTURE': folder,
            'VICTORY_CAPTURE': 'D:/OldSession/presented',
            'VICTORY_CAPTURE_ON_REQUEST': '1',
        }), {'VICTORY_SAVE_CAPTURE': folder})

    def test_memory_capture_survives_session_output_filter(self):
        profile = {
            'VICTORY_LAND_CAPTURE': '1',
            'VICTORY_LAND_CAPTURE_MB': '128',
            'VICTORY_CAPTURE': 'old-session/images',
            'VICTORY_CAPTURE_ON_REQUEST': '1',
            'VICTORY_SEND_POOL_PROFILE': 'old-session/profile',
            'VICTORY_GPU_OWNED': '0',
            'VICTORY_SHARED_MEMORY': '0',
        }
        original = dict(profile)
        self.assertEqual(profile_native_environment(profile), {
            'VICTORY_LAND_CAPTURE': '1',
            'VICTORY_LAND_CAPTURE_MB': '128',
            'VICTORY_GPU_OWNED': '0',
            'VICTORY_SHARED_MEMORY': '0',
        })
        self.assertEqual(profile, original)
        self.assertEqual(profile_native_environment({'VICTORY_LAND_CAPTURE': '0'}),
                         {'VICTORY_LAND_CAPTURE': '0'})


if __name__ == '__main__':
    unittest.main()
