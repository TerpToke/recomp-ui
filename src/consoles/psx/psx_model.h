// psx_model.h — 3D models read straight from the player's own PS1 disc.
//
// A title's theme can name models that live on its disc ([finds] model), and
// the launcher shows them without shipping a byte of the game: like
// psx_disc_art.h, nothing is copied, cached or written anywhere.
//
// Every game had its own model files. The one that fits is found by looking
// at the data; psx_model_format.h is what a new game's reader provides.
//
// Drawing is on the CPU, into an RGBA picture, so it needs no GL beyond the
// textures the launcher already uses and looks the same everywhere.

#ifndef RECOMPUI_PSX_MODEL_H
#define RECOMPUI_PSX_MODEL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PsxModel PsxModel;

// Parses a whole model file. NULL if no format knows it or it is damaged.
PsxModel* psx_model_parse(const uint8_t* data, size_t len);
// The same, for a file that holds many models: `item` says which (0 = the only one).
// Its upper 16 bits can name one animation, by the file's own number. A second
// file the first one needs goes right after it in `data`.
PsxModel* psx_model_parse_item(const uint8_t* data, size_t len, int item);
// The same with only parts first..last of it, counted from 1, and those too that the file
// keeps hidden. `in_row` stands them side by side, for parts it never places.
PsxModel* psx_model_parse_parts(const uint8_t* data, size_t len, int item, int first, int last, int in_row);
void psx_model_free(PsxModel* a);

int psx_model_triangles(const PsxModel* a);
int psx_model_is_place(const PsxModel* a); // a whole level: best seen from above, and big enough to look around in
int psx_model_frames(const PsxModel* a);   // poses in the file, at least 1
float psx_model_rate(const PsxModel* a);   // poses a second, 0 when the file doesn't say

// The moves the file itself lists: each is the poses to go through, one a
// step at 15 a second. A file that lists none has 0.
typedef struct {
    int pose;
    int skin;            // for PsxModelView.skin
} PsxModelStep;
int psx_model_moves(const PsxModel* a);
int psx_model_move(const PsxModel* a, int move, const PsxModelStep** steps);   // how many steps

typedef struct {
    int first, last;     // the poses that must all fit in the picture
    int from, to;        // the pose drawn: between these two...
    float blend;         // ...0 = from, 1 = to
    float yaw, pitch;    // radians; 0, 0 faces the viewer
    float zoom;          // 1 = the whole model, whichever way it is turned
    float rise;          // looks higher up the model: 1 = its top, -1 = its feet
    float aside, ahead;  // for a place: looks at the ground that far from its middle, across
                         // and up the picture; 1 = its edge
    int in_place;        // for a walk or run that covers ground: keep it on the spot,
                         // so that last runs on into first
    int texture;         // 1 + the texture to put on every triangle; 0 = each its own
    int skin;            // 1 + the texture to put in place of the model's first one,
                         // which is how a face changes in mid-move; 0 = as it is
    int console;         // draw it as the console would: coarse pixels, vertices
                         // snapped to them, 15-bit colour, uncorrected textures
    int raw;             // for a before and after: PSX_MODEL_RAW, one sample a pixel
                         // with no smoothing or dither, plus what to leave as it was
    int lines;           // with raw: the console lines the picture is tall, which
                         // is what vertices snap to (0 = the picture's own)
} PsxModelView;
enum {
    PSX_MODEL_RAW = 1,
    PSX_MODEL_SNAP = 2,      // vertices on whole console pixels
    PSX_MODEL_AFFINE = 4,    // textures uncorrected
    PSX_MODEL_SMOOTH = 8,    // textures blended between their pixels
};

// Width over height of the space the model needs over poses first..last,
// whichever way it is turned.
float psx_model_aspect(PsxModel* a, int first, int last, int in_place);

// The ground under the model's feet, as an ellipse in a w x h picture of `view`:
// centre x, centre y, half its width, half its height.
void psx_model_floor(PsxModel* a, const PsxModelView* view, float w, float h, float out[4]);

// Draws into `rgba` (w*h*4 bytes, straight alpha, clear where the model isn't).
// Returns 1 on success, 0 when out of memory or given a bad size.
int psx_model_render(PsxModel* a, const PsxModelView* view, uint8_t* rgba, int w, int h);

// The same picture, with the filling shared between threads. `share` calls
// band(job, i) once for every i in 0..bands-1, on whichever threads and in any
// order, and returns when all are done. Most of the time a picture takes is in there.
typedef void (*PsxModelShare)(void (*band)(void* job, int i), void* job, int bands);
int psx_model_render_shared(PsxModel* a, const PsxModelView* view, uint8_t* rgba, int w, int h, PsxModelShare share);

#ifdef __cplusplus
}
#endif

#endif
