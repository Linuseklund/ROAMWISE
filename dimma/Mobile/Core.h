#pragma once

#include <stdint.h>

// The synth as plain C, for the web page (WebAssembly) and the iPhone app.
// Everything the screen calls is safe while dimmaRender runs on an audio
// thread, except dimmaPrepare.
#ifdef __cplusplus
extern "C" {
#endif

enum { dimmaNumValues = 50, dimmaMaxSteps = 32 };

typedef struct Dimma Dimma;

Dimma* dimmaCreate (void);
void   dimmaDestroy (Dimma*);
void   dimmaPrepare (Dimma*, double sampleRate, int maxFrames);
void   dimmaRender (Dimma*, float* left, float* right, int frames);

// Values in real units, in the order of DIMMA_PARAMETERS; 16 or 32 steps, each 0 to 3.
void dimmaSet (Dimma*, const float* values, const int32_t* steps, int numSteps);
void dimmaNote (Dimma*, int note, int velocity); // velocity 0 lets go
void dimmaPanic (Dimma*);

// step, root, then the sounding notes as four 32-bit masks
void dimmaState (const Dimma*, int32_t* six);

// The latest 2048 pairs of samples, for drawing.
void dimmaWave (const Dimma*, int16_t* out);
enum { dimmaWaveLength = 2048 };

// Slow (up to a second): not for an audio thread. A module below 0 rolls everything.
void dimmaRoll (Dimma*, float* values, int module, uint32_t seed);
void dimmaPattern (Dimma*, int32_t* steps, int numSteps, uint32_t seed);

#ifdef __cplusplus
}
#endif
