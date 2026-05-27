import os
import time


counter = 0
pid = os.getpid()

while True:
    print(f"[python_worker] pid={pid} counter={counter}", flush=True)
    counter += 1
    time.sleep(2)
