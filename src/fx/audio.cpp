#include "fx/audio.h"

namespace audio {
namespace {

// packed little-endian layout (WLED usermods/audioreactive, struct audioSyncPacket)
constexpr size_t kOffRaw = 8, kOffSmth = 12, kOffPeak = 16, kOffBands = 18, kOffMajor = 40;

uint8_t toByte(const uint8_t* p) {
    float v;
    memcpy(&v, p, sizeof v);
    if (!(v > 0)) return 0;     // also NaN
    return v >= 255 ? 255 : uint8_t(v);
}

}  // namespace

bool parse(const uint8_t* p, size_t len, AudioFrame& out) {
    if (!p || len != kPacketV2 || memcmp(p, "00002", 6) != 0) return false;
    out.volRaw = toByte(p + kOffRaw);
    out.vol = toByte(p + kOffSmth);
    out.peak = p[kOffPeak] != 0;
    memcpy(out.bands, p + kOffBands, sizeof out.bands);
    float hz;
    memcpy(&hz, p + kOffMajor, sizeof hz);
    out.peakHz = !(hz > 0) ? 0 : hz >= 65535 ? 65535 : uint16_t(hz);
    ++out.seq;
    return true;
}

}  // namespace audio
