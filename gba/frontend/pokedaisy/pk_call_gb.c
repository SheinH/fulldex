// See pk_call_gb.h. Adapted from PokeDaisy by Lidor Itzhari - https://github.com/lidor30/pokedaisy (GPL 3). C, as
// mGBA's SM83 headers are.
#include "pk_call_gb.h"

#include <mgba/core/core.h>
// (Built with mGBA's Game Boy core always on: gba/CMakeLists.txt sets M_CORE_GB.)
#include <mgba/internal/gb/gb.h>
#include <mgba/internal/gb/io.h>
#include <mgba/internal/sm83/sm83.h>

int pk_gb_park(struct mCore* core, uint16_t spin) {
    if (!core || core->platform(core) != mPLATFORM_GB) return 0;
    struct GB* gb = (struct GB*) core->board;
    struct SM83Core* cpu = (struct SM83Core*) core->cpu;
    for (int i = 0; i < 5000000; i++) {
        core->step(core); // (ends on an instruction boundary)
        if (gb->memory.ime && (gb->memory.ie & 1) && (gb->memory.io[GB_REG_LCDC] & 0x80) && !cpu->halted && !cpu->irqPending) {
            // (A spin in WRAM - Red and Blue's bank 0 holds no `jr @` - is written there first, in bytes the parked game
            // never touches again.)
            if (spin >= 0xC000 && spin < 0xDFFF) {
                core->busWrite8(core, spin, 0x18);
                core->busWrite8(core, (uint16_t) (spin + 1), 0xFE);
            }
            cpu->pc = spin;
            cpu->memory.setActiveRegion(cpu, cpu->pc);
            return 1;
        }
    }
    return 0;
}

int pk_gb_call(struct mCore* core, uint16_t fn, uint8_t a, uint8_t c, uint16_t ret) {
    if (!core || core->platform(core) != mPLATFORM_GB) return 0;
    struct GB* gb = (struct GB*) core->board;
    struct SM83Core* cpu = (struct SM83Core*) core->cpu;
    const int ime = gb->memory.ime;
    const int pending = cpu->irqPending;
    gb->memory.ime = 0;
    cpu->irqPending = 0;
    cpu->sp -= 2;
    core->busWrite8(core, cpu->sp, (uint8_t) (ret & 0xFF));
    core->busWrite8(core, (uint16_t) (cpu->sp + 1), (uint8_t) ((ret >> 8) & 0xFF));
    cpu->a = a;
    cpu->c = c;
    cpu->d = 0; // (and DE = c: Crystal's PlayMusic takes its song in E)
    cpu->e = c;
    cpu->halted = 0;
    cpu->pc = fn;
    cpu->memory.setActiveRegion(cpu, cpu->pc);
    int ok = 0;
    for (int i = 0; i < 2000000; i++) {
        core->step(core);
        if (cpu->pc == ret) { ok = 1; break; }
    }
    gb->memory.ime = ime;
    cpu->irqPending = pending;
    return ok;
}
