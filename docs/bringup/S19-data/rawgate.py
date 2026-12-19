"""rawgate.py: owner rule 12-19, a fix never hides the error. A step test scores the raw reading only:
check() stops the test unless the board's step filter band is off ('cal soak' reads 0 up, 0 down).
Imported by zreplay.py and zsweep.py. Run log 26.289."""
import sys, subprocess
def band_off(text):
    return 'soak band 0 up, 0 down' in text
def check():
    r = subprocess.run([sys.executable, 'zknob.py', 'cal soak'], capture_output=True, text=True, timeout=20, creationflags=0x08000000).stdout
    if not band_off(r):
        print('REFUSED: the step filter band is on (%s). A step test scores the raw reading only: cal soak 0 0.' % r.strip()[:60], flush=True)
        sys.exit(2)
if __name__ == '__main__':
    assert band_off("['  soak band 0 up, 0 down / 1000']") and not band_off("['  soak band 350 up, 900 down / 1000']") and not band_off('')
    print('rawgate self-test ok')
