"""Generate the three original River Valley menu sounds as 48 kHz PCM."""

import math
from pathlib import Path
from struct import pack
import sys
import wave


RATE = 48_000
OUT = Path(sys.argv[1])
OUT.mkdir(parents=True, exist_ok=True)


def tone(t, pitch, decay):
    if t < 0:
        return 0
    attack = min(t / .005, 1)
    overtone = .18 * math.sin(math.tau * pitch * 2.07 * t)
    return attack * math.exp(-t / decay) * (math.sin(math.tau * pitch * t) + overtone)


def write(name, duration, notes):
    frames = []
    for index in range(round(duration * RATE)):
        t = index / RATE
        tail = min((duration - t) / .018, 1)
        sample = sum(weight * tone(t - start, pitch, decay) for start, pitch, decay, weight in notes)
        frames.append(pack("<h", round(32767 * tail * sample)))
    with wave.open(str(OUT / f"{name}.wav"), "wb") as output:
        output.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        output.writeframes(b"".join(frames))


write("SW_RiverMenuOpen", .19, ((0, 410, .030, .094), (.035, 578, .036, .107)))
write("SW_RiverMenuBack", .145, ((0, 492, .023, .076), (.022, 351, .028, .080)))
write("SW_RiverSelect", .115, ((0, 622, .024, .099), (.008, 880, .013, .049)))
