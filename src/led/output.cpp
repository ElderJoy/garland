#include "led/output.h"
#include "pal/gamma.h"
#include <NeoPixelBus.h>

#ifndef LED_METHOD_ASYNC
#define LED_METHOD_ASYNC 0
#endif

// GPIO2 is UART1 TX: the UART method sends from a hardware FIFO, so Wi-Fi interrupts cannot
// corrupt the data. Sync blocks for the frame (≈30 µs per LED); async returns at once but
// keeps a second copy of the buffer.
#if LED_METHOD_ASYNC
using Method = NeoEsp8266AsyncUart1Ws2812xMethod;
#else
using Method = NeoEsp8266Uart1Ws2812xMethod;
#endif
using Bus = NeoPixelBus<NeoRgbFeature, Method>;   // channel order is applied in software

namespace {
Bus* bus = nullptr;
uint16_t count = 0;
ColorOrder order = ColorOrder::GRB;
uint16_t limitMa = 0;
uint32_t lastHash = 0;
OutputStats st;

constexpr uint16_t kMaPerChannel = 20;   // WS2812B at full drive, per colour channel
constexpr uint16_t kMaIdle = 1;          // per LED, the chip itself

inline RgbColor ordered(uint8_t r, uint8_t g, uint8_t b) {
    switch (order) {
    case ColorOrder::GRB: return RgbColor(g, r, b);
    case ColorOrder::RGB: return RgbColor(r, g, b);
    case ColorOrder::BRG: return RgbColor(b, r, g);
    case ColorOrder::RBG: return RgbColor(r, b, g);
    case ColorOrder::GBR: return RgbColor(g, b, r);
    case ColorOrder::BGR: return RgbColor(b, g, r);
    }
    return RgbColor(g, r, b);
}

// A channel that glows at full brightness keeps at least the faintest step at any brightness above 0:
// at the dimmest levels plain scaling rounds most channels to 0, so colours shift and pixels go dark.
inline uint8_t curve(uint8_t v, uint8_t bri) {
    const uint8_t g = pgm_read_byte(&kBriCurve[v]);
    const uint8_t c = uint8_t((uint16_t(g) * (uint16_t(bri) + 1)) >> 8);
    return (c == 0 && g != 0 && bri != 0) ? 1 : c;
}
}  // namespace

namespace output {

void begin(uint16_t leds) {
    setLeds(leds);
}

void setLeds(uint16_t leds) {
    if (bus && leds == count) return;
    if (bus) {
        bus->ClearTo(RgbColor(0));
        bus->Show();
        delete bus;
    }
    // the old strip may be longer than the new count: blank the tail once with a long frame
    const uint16_t blank = leds > count ? leds : count;
    if (blank > leds) {
        Bus tmp(blank, LED_PIN);
        tmp.Begin();
        tmp.Show();
        while (!tmp.CanShow()) yield();
    }
    count = leds;
    bus = new Bus(count, LED_PIN);
    bus->Begin();
    bus->Show();
    lastHash = 0;
}

void setOrder(ColorOrder o) { order = o; lastHash = 0; }
void setPowerLimit(uint16_t ma) { limitMa = ma; lastHash = 0; }
const OutputStats& stats() { return st; }
bool stale() { return lastHash == 0; }

bool show(const Scene& scene, uint8_t brightness) {
    if (!bus) return false;
    const uint16_t n = scene.leds() < count ? scene.leds() : count;
    const uint8_t bri = uint8_t((uint16_t(brightness) * (uint16_t(scene.level()) + 1)) >> 8);
    const uint8_t gN = scene.glitterCount();

    auto colorAt = [&](uint16_t i) -> Rgb {
        for (uint8_t k = 0; k < gN; ++k)
            if (scene.glitterAt(k) == i) return Rgb(255, 255, 255);
        return scene.pixel(i);
    };

    // pass 1: estimated current at this brightness
    uint8_t scale = 255;
    st.limited = false;
    uint32_t sum = 0;
    for (uint16_t i = 0; i < n; ++i) {
        const Rgb c = colorAt(i);
        sum += curve(c.r, bri) + curve(c.g, bri) + curve(c.b, bri);
    }
    uint32_t ma = sum * kMaPerChannel / 255 + uint32_t(count) * kMaIdle;
    if (limitMa && ma > limitMa) {
        const uint32_t budget = limitMa > count * kMaIdle ? limitMa - count * kMaIdle : 0;
        const uint32_t used = sum * kMaPerChannel / 255;
        scale = uint8_t(used ? budget * 255 / used : 255);
        st.limited = true;
        ma = budget + uint32_t(count) * kMaIdle;
    }
    st.milliamps = uint16_t(ma > 65535 ? 65535 : ma);

    // pass 2: write the driver buffer, hash it to skip identical frames
    uint32_t h = 2166136261u;
    for (uint16_t i = 0; i < n; ++i) {
        const Rgb c = colorAt(i);
        uint8_t r = curve(c.r, bri), g = curve(c.g, bri), b = curve(c.b, bri);
        if (scale != 255) { r = m8::scale8(r, scale); g = m8::scale8(g, scale); b = m8::scale8(b, scale); }
        h = (h ^ ((uint32_t(r) << 16) | (uint32_t(g) << 8) | b)) * 16777619u;
        bus->SetPixelColor(i, ordered(r, g, b));
    }
    for (uint16_t i = n; i < count; ++i) bus->SetPixelColor(i, RgbColor(0));
    h ^= n;
    if (h == lastHash) return false;
    lastHash = h;
    const uint32_t t0 = micros();
    bus->Show();
    st.showUs = micros() - t0;
    return true;
}

}  // namespace output
