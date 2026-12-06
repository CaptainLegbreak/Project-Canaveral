#!/usr/bin/env python3
# Diablo II balance sweep: for each Fallout 2 encounter table, a level-matched Chosen One (his level = the table's
# Diablo II area level) with gear of his level (a hunting rifle and leather to a Gauss rifle and advanced power armour:
# what a Diablo II character would have found by then) fights six of its encounters with no frames drawn
# (world_fight with "-" for the out folder), and the survival rate and life left are reported.
# Usage: balance_sweep.py <world_fight binary> <Fallout 2 folder> <table lookup names...>
import os, re, subprocess, sys

GEAR = [(8, 'Hunting Rifle', 'Leather Armor'), (16, 'Assault Rifle', 'Metal Armor'), (24, 'Laser Rifle', 'Combat Armor'),
        (32, 'Plasma Rifle', 'Power Armor'), (99, 'M72 Gauss Rifle', 'Advanced Power Armor')]

def run(binary, f2, table, seed, level):
    weapon, armour = next((w, a) for top, w, a in GEAR if level < top)
    r = subprocess.run([binary, f2, 'enc:' + table, '-', weapon, '60', 'walk', '65536', 'hostile', '0',
                        str(seed), 'no', 'no', 'x', str(level), armour], capture_output=True, text=True, timeout=60)
    return r.stdout

def main():
    if len(sys.argv) < 4:
        print(__doc__ or 'usage: balance_sweep.py <world_fight> <Fallout 2 folder> <tables...>')
        return 2
    binary, f2, tables = sys.argv[1], sys.argv[2], sys.argv[3:]
    for t in tables:
        m = re.search(r'area level (\d+)', run(binary, f2, t, 1, 4))
        area = int(m.group(1)) if m else 1
        res = []
        for seed in range(1, 7):
            o = run(binary, f2, t, seed, max(1, area))
            m = re.search(r'Chosen One (stands|falls) with (-?\d+) of (\d+)', o)
            if m: res.append((m.group(1) == 'stands', int(m.group(2)) * 100 // int(m.group(3))))
        alive = [hp for ok, hp in res if ok]
        print(f'{t:10s} area {area:2d}: survives {len(alive)}/{len(res)}, life left {sum(alive) // max(1, len(alive)):3d}%')
    return 0

if __name__ == '__main__':
    sys.exit(main())
