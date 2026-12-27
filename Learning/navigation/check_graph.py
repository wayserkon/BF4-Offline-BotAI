"""Compile and compare the dry worker with Python, outside the game process."""
import argparse
from pathlib import Path
import subprocess
import tempfile

import numpy as np

from grid import load_grid


def check(grid_dir, source, zig):
    files = sorted(grid_dir.glob('BotMod_nav5_*_ConquestLarge0.bin'))
    if not files:
        raise FileNotFoundError('No large conquest grids')
    here = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp)/'check_graph.exe'
        links = Path(temp)/'links.bin'
        subprocess.run([zig, 'cc', '-O2', '-std=gnu11', '-I', here.parents[1]/'BotPolicy',
                        '-I', source, here/'check_graph.c', source/'nav.c', '-o', exe], check=True)
        for path in files:
            grid = load_grid(path)
            native = np.where(grid.neighbors >= 0, grid.ids[grid.neighbors], -1)
            np.column_stack((grid.ids, native)).astype('<i4').tofile(links)
            subprocess.run([exe, path, links], check=True)


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--grid-dir', type=Path, required=True)
    cli.add_argument('--src', type=Path, required=True)
    cli.add_argument('--zig', default='zig')
    args = cli.parse_args()
    check(args.grid_dir, args.src, args.zig)
