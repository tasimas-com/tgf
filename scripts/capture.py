# Runs `tgf_showcase --tour`, takes a screenshot of every step and records a video.
import queue, subprocess, sys, threading, time
from pathlib import Path
import imageio_ffmpeg
from PIL import ImageGrab

exe, out = sys.argv[1], Path(sys.argv[2])
frames = out / "frames"
frames.mkdir(parents=True, exist_ok=True)
lines = queue.Queue()
process = subprocess.Popen([exe, "--tour"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           text=True, encoding="utf-8", errors="replace")
threading.Thread(target=lambda: [lines.put(l) for l in process.stdout], daemon=True).start()

log, shots, count, last = [], [], 0, None
start = time.time()
while time.time() - start < 90:
    tick = time.time()
    while not lines.empty():
        line = lines.get()
        log.append(line)
        if line.startswith("STEP "):
            _, number, name = line.split()
            shots.append((time.time() + 1.8, f"{int(number):02d}-{name}"))
            if name == "error-dialog":
                last = time.time() + 4
    image = ImageGrab.grab().convert("RGB")
    image.save(frames / f"{count:04d}.png", compress_level=1)
    count += 1
    while shots and time.time() >= shots[0][0]:
        image.save(out / f"{shots.pop(0)[1]}.png", optimize=True)
    if (last and time.time() >= last) or process.poll() is not None:
        break
    time.sleep(max(0, 0.25 - (time.time() - tick)))
rate = count / (time.time() - start)
process.kill()
(out / "showcase.log").write_text("".join(log), encoding="utf-8")
subprocess.run([imageio_ffmpeg.get_ffmpeg_exe(), "-y", "-loglevel", "error", "-framerate", f"{rate:.3f}",
                "-i", str(frames / "%04d.png"), "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2",
                "-c:v", "libx264", "-pix_fmt", "yuv420p", "-r", "10", str(out / "tour.mp4")], check=True)
for f in frames.iterdir():
    f.unlink()
frames.rmdir()
