// psx_model_format.h — what a reader for one game's model files provides.
//
// PS1 games each had their own model files, so this is the part a new title
// needs: a file like psx_model_3dactor.c that fills in a PsxModel and poses
// it. Posing, light, the camera and the drawing are shared (psx_model.c).

#ifndef RECOMPUI_PSX_MODEL_FORMAT_H
#define RECOMPUI_PSX_MODEL_FORMAT_H

#include "psx_model.h"

typedef struct { float r[9], t[3]; } PsxModelMat;   // rotation by rows, then the move

typedef struct {
    int w, h;
    uint8_t* rgba;   // from malloc; alpha 0 is see-through
} PsxModelTexture;

typedef struct {
    int v[3], part, texture;
    float n[3], c[3];     // normal, turned by its part; colour, 1 = the texture unchanged
    float u[3], t[3];     // in texels
    float corner[3][3];   // each corner's own colour, for a model with corner_light; c is then their middle
} PsxModelTri;

typedef struct {
    // Is this file one of its own? Only looks.
    int (*is)(const uint8_t* data, size_t len);
    // Sets file, poses, part_count, vert_count, and textures and tris (from
    // calloc) with their counts, `rate` if it knows one, and moves and steps if it lists any. 0 on a
    // damaged file: what it had set so far
    // is freed for it. Never reads past `len`, whatever the file says.
    int (*open)(PsxModel* m, const uint8_t* data, size_t len);
    // Every vertex of pose f into pos[slot], y up, and its parts' matrices into mats[slot].
    // A part this pose doesn't show: hidden[slot][part] = 1 (all 0 on the way in).
    void (*pose)(PsxModel* m, int f, int slot);
    void (*close)(PsxModel* m);   // frees `file`
} PsxModelFormat;

struct PsxModel {
    const PsxModelFormat* format;
    void* file;           // the format's own
    int item;             // which model, for a file that holds many (set before `open`)
    int part_first, part_last;   // draw only these, counted from 1, hidden or not; 0 = all, as
                                 // the file shows them (set before `open`)
    int in_row;           // stand them side by side, for parts the file never places (the same)
    float rate;           // poses a second, 0 when the file doesn't say
    int part_count, poses, vert_count;
    PsxModelTexture* textures;
    int texture_count;
    PsxModelTri* tris;
    int tri_count;
    int corner_light;     // light runs smoothly from corner to corner
    int one_sided;        // a triangle shows only from its front, as on the console: for a
                          // place, which is looked into from outside (set by `open`)
    PsxModelStep* steps;  // every move's, one after the other; from malloc
    int* moves;           // where each starts in steps, and one more for the end
    int move_count;
    // The rest is psx_model.c's.
    float* pos[2];        // two poses' vertices, xyz
    PsxModelMat* mats[2]; // and their part matrices
    uint8_t* hidden[2];   // and the parts they leave out
    int fit_first, fit_last, fit_still;  // the poses `fit` was measured over, and how
    float stride[2];                     // x, z taken off per pose after fit_first
    float fit_radius, fit_deep, fit_lo, fit_hi, fit_x, fit_z;
    float* depth;         // drawing scratch, grown as needed
    uint8_t* color;
    size_t scratch;
    struct PsxModelFace* faces;   // the triangles in the picture being drawn
};

extern const PsxModelFormat psx_model_3dactor;   // Wild Thornberrys: Animal Adventures
extern const PsxModelFormat psx_model_bzz;       // Jersey Devil
extern const PsxModelFormat psx_model_pairs;     // Rugrats: Search for Reptar, the early models left on it
extern const PsxModelFormat psx_model_db;        // ...its finished ones, and whole levels

#endif
