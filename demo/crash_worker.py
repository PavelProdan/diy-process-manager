import os
import time


print(f"[crash_worker] pornesc cu pid={os.getpid()}", flush=True)

for i in range(5):
    print(f"[crash_worker] pas={i}", flush=True)
    time.sleep(1)

print("[crash_worker] ies intentionat cu cod 1", flush=True)
raise SystemExit(1)
