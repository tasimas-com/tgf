# Screenshot of the sample error box on a real desktop.
import subprocess, sys, time
from pathlib import Path
from PIL import ImageGrab

out = Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
process = subprocess.Popen([sys.argv[1], "--show-dialog"])
time.sleep(8)
ImageGrab.grab().convert("RGB").save(out / "dialog.png", optimize=True)
process.kill()
