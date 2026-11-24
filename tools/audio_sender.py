#!/usr/bin/env python3
"""Send WLED Audio Sync v2 packets to garlands on this Wi-Fi, so the sound effects can be tried
without a microphone device.

  python3 tools/audio_sender.py                  # synthetic: 120 BPM beat, sweeping bands
  python3 tools/audio_sender.py --seconds 10     # stop after 10 s
  python3 tools/audio_sender.py --mic            # real sound from the PC microphone / loopback
  python3 tools/audio_sender.py --to 192.168.0.77   # unicast to one garland instead of multicast

--mic needs:  pip install sounddevice numpy   (on Linux also the PortAudio library, e.g. libportaudio2)
Packet layout: docs/07_ideas_sound.md ("WLED Audio Sync").
"""
import argparse
import math
import socket
import struct
import sys
import time

GROUP, PORT = "239.0.0.1", 11988
PERIOD = 0.02   # 50 packets/s, like WLED


def packet(raw, smooth, peak, bands, major_hz, counter):
    bands = bytes(max(0, min(255, int(b))) for b in bands)
    return struct.pack("<6s2sffBB16sHff", b"00002\0", b"\0\0", float(raw), float(smooth),
                       1 if peak else 0, counter & 0xFF, bands, 0, float(sum(bands)), float(major_hz))


def synthetic(t):
    """120 BPM kick, a band hump sweeping bass → treble every 4 s, hi-hat on the off-beats."""
    beat_t = t % 0.5
    kick = math.exp(-beat_t * 9)
    sweep = (t / 4) % 1 * 15
    hat = math.exp(-((t + 0.25) % 0.5) * 30)
    bands = []
    for b in range(16):
        v = 40 * math.exp(-((b - sweep) ** 2) / 3) + (200 * kick if b < 3 else 0) + (150 * hat if b > 11 else 0)
        bands.append(30 + v)
    vol = 60 + 180 * kick
    return vol, vol, beat_t < PERIOD, bands, 60 + 3000 * sweep / 15


class Mic:
    def __init__(self):
        try:
            import numpy as np
            import sounddevice as sd
        except ImportError:
            sys.exit("--mic needs: pip install sounddevice numpy")
        self.np, self.rate, self.n = np, 22050, 1024
        self.buf = np.zeros(self.n, dtype=np.float32)
        self.smooth, self.bass_avg, self.last_beat = 0.0, 0.0, 0.0
        # 16 log-spaced bands, 60 Hz … 10 kHz
        edges = np.geomspace(60, 10000, 17)
        freqs = np.fft.rfftfreq(self.n, 1 / self.rate)
        self.bins = [(int(np.searchsorted(freqs, edges[i])), max(int(np.searchsorted(freqs, edges[i + 1])),
                      int(np.searchsorted(freqs, edges[i])) + 1)) for i in range(16)]
        self.freqs = freqs
        self.stream = sd.InputStream(channels=1, samplerate=self.rate, blocksize=self.n // 2, callback=self._cb)
        self.stream.start()

    def _cb(self, data, frames, t, status):
        self.buf = self.np.roll(self.buf, -frames)
        self.buf[-frames:] = data[:, 0]

    def frame(self, t):
        np = self.np
        x = self.buf * np.hanning(self.n)
        mag = np.abs(np.fft.rfft(x))
        bands = [20 * math.log10(1 + mag[a:b].mean() * 40) * 6 for a, b in self.bins]
        raw = min(255.0, float(np.sqrt(np.mean(self.buf ** 2))) * 2000)
        self.smooth = self.smooth * 0.8 + raw * 0.2
        bass = sum(bands[:3]) / 3
        peak = bass > self.bass_avg * 1.35 + 8 and t - self.last_beat > 0.15
        if peak:
            self.last_beat = t
        self.bass_avg = self.bass_avg * 0.95 + bass * 0.05
        return raw, self.smooth, peak, bands, float(self.freqs[int(np.argmax(mag[1:])) + 1])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mic", action="store_true", help="real sound from the default input device")
    ap.add_argument("--seconds", type=float, default=0, help="stop after this long (0 = until Ctrl+C)")
    ap.add_argument("--to", default=GROUP, help=f"target address (default multicast {GROUP})")
    a = ap.parse_args()

    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
    s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 2)
    src = Mic() if a.mic else None
    start = time.monotonic()
    nxt, counter = start, 0
    print(f"sending {'microphone' if src else 'synthetic 120 BPM'} audio to {a.to}:{PORT}, Ctrl+C stops")
    try:
        while not a.seconds or time.monotonic() - start < a.seconds:
            t = time.monotonic() - start
            s.sendto(packet(*(src.frame(t) if src else synthetic(t)), counter), (a.to, PORT))
            counter += 1
            nxt += PERIOD
            time.sleep(max(0.0, nxt - time.monotonic()))
    except KeyboardInterrupt:
        pass
    print(f"sent {counter} packets")


if __name__ == "__main__":
    main()
