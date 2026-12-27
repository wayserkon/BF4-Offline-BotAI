"""Read the dry NAV5 graph as stored, before any live stair re-probes.

Dense row numbers are used for training and rendering. ids[row] remains the
original six-layer node id. See BotPolicy/path_graph.h for the worker graph.
"""
from dataclasses import dataclass
from pathlib import Path
import struct

import numpy as np

HEADER = struct.Struct('<4s32sfffiii')
DIRECTIONS = ((1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1), (0, -1), (1, -1))


@dataclass
class Grid:
    name: str
    step: float
    xyz: np.ndarray
    neighbors: np.ndarray
    ids: np.ndarray
    fences: np.ndarray
    origin: tuple
    cells: np.ndarray

    def nearest(self, points, radius=3.0, height=1.2):
        """Closest 3-D node inside a horizontal radius and vertical band."""
        p = np.asarray(points, dtype=np.float64).reshape(-1, 3)
        if not np.isfinite([radius, height]).all() or radius < 0 or height < 0:
            raise ValueError('Invalid projection limits')
        rows, cols, _ = self.cells.shape
        uv = (p[:, [0, 2]] - self.origin) / self.step
        reach = int(np.ceil(radius / self.step))
        if reach > 32:
            raise ValueError('Use a local search radius (at most 32 cells)')
        pick = np.full(len(p), -1, np.int32)
        active = np.flatnonzero(np.isfinite(p).all(axis=1) & (uv >= -reach).all(axis=1) &
                                (uv <= [cols+reach, rows+reach]).all(axis=1))
        center = np.floor(uv[active]+.5).astype(np.int32)
        best = np.full(len(p), np.inf)
        for dx in range(-reach, reach+1):
            for dz in range(-reach, reach+1):
                x, z = center[:, 0]+dx, center[:, 1]+dz
                dist2 = ((x-uv[active, 0])**2 + (z-uv[active, 1])**2)*self.step**2
                valid = ((x >= 0) & (x < cols) & (z >= 0) & (z < rows) &
                         (dist2 <= radius**2) & (dist2 < best[active]))
                slots = active[valid]
                if not len(slots):
                    continue
                candidates = self.cells[z[valid], x[valid]]
                dy = abs(self.xyz[candidates, 1]-p[slots, 1, None])
                dy[(candidates < 0) | (dy > height)] = np.inf
                ix = (np.arange(len(slots)), dy.argmin(axis=1))
                cost = dy[ix]**2 + dist2[valid]
                keep = cost < best[slots]
                pick[slots[keep]] = candidates[ix][keep]
                best[slots[keep]] = cost[keep]
        return pick


def load_grid(path):
    """Resolve the nearest step, then a drop, then a climb. Dry walking only."""
    path = Path(path)
    with path.open('rb') as stream:
        header = stream.read(HEADER.size)
        if len(header) != HEADER.size:
            raise ValueError('Truncated NAV5 header')
        magic, name, x0, z0, step, w, h, layers = HEADER.unpack(header)
        n = w*h*layers
        if (magic != b'NAV5' or layers != 6 or min(w, h) < 2 or w*h > 1_500_000 or
                not .4 <= step <= 5 or not np.isfinite([x0, z0]).all() or
                path.stat().st_size != HEADER.size + n*7):
            raise ValueError('Invalid NAV5 grid or file length')
        heights = np.fromfile(stream, '<f4', n)
        flags, edges, fences = np.fromfile(stream, np.uint8, n*3).reshape(3, n)
    walk = (flags & 1 != 0) & np.isfinite(heights)
    ids = np.flatnonzero(walk & (flags & 2 == 0)).astype(np.int32)
    if not len(ids):
        raise ValueError('No dry surfaces')
    index = np.full(n, -1, np.int32)
    index[ids] = np.arange(len(ids))
    x, z = ids//6 % w, ids//6//w
    xyz = np.column_stack((x*step+x0, heights[ids], z*step+z0)).astype(np.float32)
    neighbors = np.full((len(ids), 8), -1, np.int32)
    for d, (dx, dz) in enumerate(DIRECTIONS):
        ok = ((edges[ids] & (1 << d) != 0) & (x+dx >= 0) & (x+dx < w) &
              (z+dz >= 0) & (z+dz < h))
        src = np.flatnonzero(ok)
        dest = (ids[src]//6 + dx+w*dz)*6
        # Preserve the pinned adapter's tie-breaking for stacked surfaces.
        base = heights[ids[src]]
        limit = np.float32(.9)*np.float32(1.41 if d % 2 else 1)
        best = np.full(len(src), np.inf, np.float32)
        choice = np.full(len(src), -1, np.int32)
        for k in range(6):
            j = dest+k
            delta = heights[j]-base
            diff = abs(delta)
            cost = np.where(diff <= limit, diff, np.where((delta < -.9) & (delta >= -4),
                            diff+2, np.where((delta > .9) & (delta <= 2.6), diff+7, np.inf)))
            use = walk[j] & np.isfinite(cost) & ((cost < best) | ((cost == best) & (delta >= -limit)))
            best[use] = cost[use]
            choice[use] = j[use]
        keep = (choice >= 0) & (abs(heights[choice]-base) <= 2.6)
        neighbors[src[keep], d] = index[choice[keep]]
    for d in range(1, 8, 2):
        neighbors[(neighbors[:, d-1] < 0) & (neighbors[:, (d+1) % 8] < 0), d] = -1
    return Grid(name.split(b'\0')[0].decode('ascii'), step, xyz, neighbors,
                ids, fences[ids], (x0, z0), index.reshape(h, w, 6))
