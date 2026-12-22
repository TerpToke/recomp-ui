#!/usr/bin/env python3
"""Makes the launcher's picture frame ([finds] frame) from frame art.

The art is one square-on frame, its middle and its outside a flat colour the
frame itself doesn't use (magenta is the usual one). This takes that colour
out, soft edges and shadows included, trims the picture, finds how wide the
sides are and how far the corners' ornaments reach, and prints the theme line.

    python3 tools/launcher_frame.py art.png launcher/assets/img/frame.png

Look at the result: if it takes a plain stretch for part of a corner, or cuts
an ornament, say where the corners end with --corner (in the art's pixels).
Needs Pillow and numpy.
"""
import argparse
import sys

import numpy as np
from PIL import Image


def key_out(rgb: np.ndarray) -> np.ndarray:
    """The art as RGBA in 0..1, with the backdrop's share of every pixel removed."""
    h, w = rgb.shape[:2]
    middle = rgb[h * 9 // 20:h * 11 // 20, w * 9 // 20:w * 11 // 20].reshape(-1, 3)
    back = np.median(middle, axis=0)
    # The backdrop is told apart by how far two channels stand over the third.
    low = int(np.argmin(back))
    high = [c for c in range(3) if c != low]
    strength = min(back[high]) - back[low]
    if strength < 0.4:
        sys.exit('The middle of the art is not a strong flat colour such as magenta, so it cannot be taken out.')
    share = np.clip((rgb[..., high].min(axis=2) - rgb[..., low]) / strength, 0.0, 1.0)
    share[share < 0.04] = 0.0
    share[share > 0.93] = 1.0
    alpha = 1.0 - share
    colour = np.clip((rgb - share[..., None] * back) / np.maximum(alpha, 1e-3)[..., None], 0.0, 1.0)
    # The art's own outline is often tinted by the backdrop. The third channel
    # isn't, so along the edges it keeps the shading and the hue comes from
    # just inside.
    edge = share > 0.5
    reach = max(3, min(h, w) // 300)
    for _ in range(reach):
        edge = edge | np.roll(edge, 1, 0) | np.roll(edge, -1, 0) | np.roll(edge, 1, 1) | np.roll(edge, -1, 1)
    inside = spread_colour(np.dstack([colour, ~edge]), reach * 3)[..., :3]
    hue = inside / np.maximum(inside[..., low], 0.02)[..., None]
    fixed = np.minimum(colour, hue * colour[..., low, None])
    colour = np.where(edge[..., None], fixed, colour)
    return np.dstack([colour, alpha])


def spread_colour(rgba: np.ndarray, reach: int = 8) -> np.ndarray:
    """Gives clear pixels their solid neighbours' colour, so scaling draws no dark or pink rim."""
    out = rgba.copy()
    known = out[..., 3] > 0.5
    out[~known, :3] = 0.0
    for _ in range(reach):
        total = np.zeros(out.shape[:2] + (3,))
        count = np.zeros(out.shape[:2])
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            near = np.roll(known, (dy, dx), (0, 1))
            total += np.roll(out[..., :3], (dy, dx), (0, 1)) * near[..., None]
            count += near
        grow = ~known & (count > 0)
        out[grow, :3] = total[grow] / count[grow][:, None]
        known |= grow
    # Half-clear pixels keep the colour they had.
    half = (rgba[..., 3] > 0.05) & (rgba[..., 3] <= 0.5)
    out[half, :3] = rgba[half, :3]
    return out


def strips(rgba: np.ndarray):
    """The four sides, each turned so that outside is up."""
    return [np.rot90(rgba, k) for k in range(4)]


def side_width(strip: np.ndarray) -> int:
    """From the picture's edge to the side's inner edge, halfway along."""
    h, w = strip.shape[:2]
    columns = strip[:h // 2, w * 2 // 5:w * 3 // 5, 3] > 0.5
    return int(np.median([np.flatnonzero(c)[-1] + 1 if c.any() else 0 for c in columns.T]))


def corner_reach(strip: np.ndarray, side: int) -> int:
    """How far from the left end the strip still differs from its plain middle."""
    w = strip.shape[1]
    band = strip[:side * 3, :, :3] * strip[:side * 3, :, 3:]
    band = np.dstack([band, strip[:side * 3, :, 3]])
    width = max(3, side // 4)
    smooth = np.apply_along_axis(lambda row: np.convolve(row, np.ones(width) / width, 'same'), 1, band)
    plain = smooth[:, w * 2 // 5:w * 3 // 5]
    usual, wander = np.median(plain, axis=1, keepdims=True), np.abs(plain - np.median(plain, axis=1, keepdims=True)).mean()
    off = np.abs(smooth - usual).mean(axis=(0, 2))[:w * 2 // 5]
    odd = np.flatnonzero(off > max(wander * 2.5, 0.012))
    return int(odd[-1]) + width if odd.size else side


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('art')
    ap.add_argument('out')
    ap.add_argument('--corner', type=int, help="how far the corners reach, in the art's pixels")
    ap.add_argument('--side', type=int, default=64, help='how wide the sides are in the result, in pixels')
    ap.add_argument('--shown', type=int, default=20, help='how wide the launcher shows them')
    args = ap.parse_args()

    rgba = key_out(np.asarray(Image.open(args.art).convert('RGB'), dtype=np.float64) / 255.0)
    solid = rgba[..., 3] > 0.5
    rows, cols = np.flatnonzero(solid.mean(axis=1) > 0.002), np.flatnonzero(solid.mean(axis=0) > 0.002)
    if not rows.size or not cols.size:
        sys.exit('Nothing is left once the backdrop is out.')
    top, left = rows[0], cols[0]
    rgba = rgba[top:rows[-1] + 1, left:cols[-1] + 1]

    sides = [side_width(s) for s in strips(rgba)]
    side = max(sides)
    if min(sides) == 0 or side > min(rgba.shape[:2]) // 4:
        sys.exit(f'The sides could not be measured (got {sides}). Is the middle of the art the backdrop colour?')
    if max(sides) - min(sides) > side * 0.15:
        print(f'note: the sides are not equally wide ({sides}); the widest is used')
    if args.corner:
        corner = args.corner
    else:
        ends = [corner_reach(end, side) for s in strips(rgba) for end in (s, s[:, ::-1])]
        corner = max(ends)
    corner = min(max(corner, side), min(rgba.shape[:2]) * 9 // 20)

    scale = min(1.0, args.side / side)   # never larger than it was drawn
    picture = Image.fromarray((spread_colour(rgba) * 255.0 + 0.5).astype(np.uint8), 'RGBA')
    size = tuple(max(1, round(v * scale)) for v in picture.size)
    # Colour and clearness are scaled apart, which the spread colour makes safe.
    parts = [c.resize(size, Image.LANCZOS) for c in picture.split()]
    Image.merge('RGBA', parts).save(args.out)
    print(f'{args.out}: {size[0]}x{size[1]}, corners {round(corner * scale)}, sides {round(side * scale)}')
    print(f'frame = img/{args.out.replace(chr(92), "/").rsplit("/", 1)[-1]}, {round(corner * scale)}, {round(side * scale)}, {args.shown}')


if __name__ == '__main__':
    main()
