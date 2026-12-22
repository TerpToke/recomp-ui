// psx_actor.h — 3D models read straight from the player's own PS1 disc.
//
// Reads "3DACTOR_MAX" actor files: a tree of parts with flat-shaded, textured
// triangles, keyframed part matrices and per-frame vertex offsets (the format
// of Wild Thornberrys: Animal Adventures' .WDL files). A title's theme can
// name models that live on its disc ([finds] model), and the launcher shows
// them without shipping a byte of the game: like psx_disc_art.h, nothing is
// copied, cached or written anywhere.
//
// Drawing is on the CPU, into an RGBA picture, so it needs no GL beyond the
// textures the launcher already uses and looks the same everywhere.

#ifndef RECOMPUI_PSX_ACTOR_H
#define RECOMPUI_PSX_ACTOR_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PsxActor PsxActor;

// Parses a whole actor file. NULL if the data isn't one or is damaged.
PsxActor* psx_actor_parse(const uint8_t* data, size_t len);
void psx_actor_free(PsxActor* a);

int psx_actor_triangles(const PsxActor* a);
int psx_actor_frames(const PsxActor* a);   // poses in the file, at least 1

typedef struct {
    int first, last;     // the poses that must all fit in the picture
    int from, to;        // the pose drawn: between these two...
    float blend;         // ...0 = from, 1 = to
    float yaw, pitch;    // radians; 0, 0 faces the viewer
    float zoom;          // 1 = the whole model, whichever way it is turned
    float rise;          // looks higher up the model: 1 = its top, -1 = its feet
    int in_place;        // for a walk or run that covers ground: keep it on the spot,
                         // so that last runs on into first
    int console;         // draw it as the console would: coarse pixels, vertices
                         // snapped to them, 15-bit colour, uncorrected textures
} PsxActorView;

// Width over height of the space the model needs over poses first..last,
// whichever way it is turned.
float psx_actor_aspect(PsxActor* a, int first, int last);

// The ground under the model's feet, as an ellipse in a w x h picture of `view`:
// centre x, centre y, half its width, half its height.
void psx_actor_floor(PsxActor* a, const PsxActorView* view, float w, float h, float out[4]);

// Draws into `rgba` (w*h*4 bytes, straight alpha, clear where the model isn't).
// Returns 1 on success, 0 when out of memory or given a bad size.
int psx_actor_render(PsxActor* a, const PsxActorView* view, uint8_t* rgba, int w, int h);

#ifdef __cplusplus
}
#endif

#endif
