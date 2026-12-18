from pathlib import Path
import shutil,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1]
class RepeatFrameTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which('c++') and shutil.which('sdl2-config'),'C++ and SDL required')
    def test_repeat_copies_kept_picture(self):
        with tempfile.TemporaryDirectory(prefix='fulldex-repeat-frame-') as folder:
            exe=Path(folder)/'repeat'
            flags=subprocess.check_output(['sdl2-config','--cflags','--libs'],text=True).split()
            subprocess.run(['c++','-O2','-std=c++17','-I'+str(ROOT/'frontend'),str(ROOT/'tests/test_repeat_frame.cpp'),'-o',str(exe)]+flags,check=True)
            subprocess.run([str(exe)],check=True,timeout=30)
