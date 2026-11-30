// Palettes: PROGMEM definitions (palettes.def) and the runtime 256-entry lookup table.
#pragma once

#include "platform.h"
#include "fx/color.h"
#include "fx/rng.h"

enum PalGroup : uint8_t { G_XMAS, G_WARM, G_COLD, G_COLOR, G_CUSTOM, G_GREEN };
enum PalFlag : uint8_t { F_BRIGHT = 1, F_PREGAMMA = 2 };
enum class PalKind : uint8_t { List, Gradient };

struct PaletteDef {
    const char* id;         // PROGMEM
    const char* name;       // PROGMEM
    const void* data;       // PROGMEM: uint32_t[count] (List) or uint8_t[count*4] (Gradient)
    uint8_t count;
    PalKind kind;
    uint8_t flags;
    uint8_t group;
};

namespace pal {
uint8_t count();
PaletteDef def(uint8_t index);       // copied out of flash
int find(const char* id);            // -1 if unknown
}  // namespace pal

class Palette {
public:
    static constexpr uint8_t kMaxClean = 16;

    void load(uint8_t index);
    void loadList(const Rgb* colors, uint8_t n, bool bright, bool pregamma);
    void loadGradient(const uint8_t* stops, uint8_t n, bool bright, bool pregamma);  // stops in RAM
    void single(Rgb c);

    // smooth position along the palette, 0..255 (cyclic for lists)
    Rgb at(uint8_t i) const { return _lut[i]; }
    bool bright() const { return _bright; }

    // the palette's own colours ("clean" colours of the ESPurna garland)
    uint8_t cleanCount() const { return _nclean; }
    Rgb clean(uint16_t i) const { return _clean[i % _nclean]; }
    Rgb rndClean(Rng& r) const { return _clean[r.below(_nclean)]; }
    // blend of two neighbouring / two random clean colours at a random point
    Rgb rndNeighborInterp(Rng& r) const;
    Rgb rndInterp(Rng& r) const;
    // a random colour far from prev (≤ 10 tries); never black for a one-colour palette
    Rgb contrast(Rgb prev, Rng& r) const;
    // the clean colour farthest from ref
    Rgb farClean(Rgb ref) const;

private:
    void setClean(const Rgb* c, uint8_t n);
    Rgb _lut[256];
    Rgb _clean[kMaxClean];
    uint8_t _nclean = 1;
    bool _bright = true;
};
