#!/usr/bin/env python3
"""Valida as 16 fases originais de grade larga 32x14 lidas de src/lode-runner-rg6.c.

BFS de alcancabilidade ignorando guardas: andar, cair, escada,
corda (atravessar e largar) e cavar o tijolo diagonal-abaixo.
Confere que todo ouro e a base da escada de saida sao
alcancaveis a partir do inicio e que a coluna da saida esta
livre ate o topo. Nao prova que a fase e facil - so que nao
tem ouro/saida isolados por desenho.
"""
import re
import sys

src = open("src/lode-runner-rg6.c").read()
block = src[src.index("level_data"):src.index("};", src.index("level_data"))]
rows = re.findall(r'"([.#@H\-$PGXF]{32})"', block)
assert len(rows) == 16 * 14, len(rows)
LEVELS = [rows[i * 14:(i + 1) * 14] for i in range(16)]
COLS, ROWS = 32, 14
SOLID = set("#@")


def parse(lv):
    grid = [list(r) for r in lv]
    start = exitb = None
    golds, guards = [], []
    for r in range(ROWS):
        for c in range(COLS):
            ch = grid[r][c]
            if ch == 'P':
                start = (c, r); grid[r][c] = '.'
            elif ch == 'G':
                guards.append((c, r)); grid[r][c] = '.'
            elif ch == '$':
                golds.append((c, r)); grid[r][c] = '.'
            elif ch == 'X':
                exitb = (c, r); grid[r][c] = '.'
    return grid, start, exitb, golds, guards


def cell(grid, c, r):
    if c < 0 or c >= COLS:
        return '@'
    if r < 0:
        return '.'
    if r >= ROWS:
        return '@'
    return grid[r][c]


def supported(grid, c, r):
    if cell(grid, c, r) in 'H-':
        return True
    below = cell(grid, c, r + 1)
    return below in SOLID or below == 'H'


def fall(grid, c, r):
    while not supported(grid, c, r):
        r += 1
        if r >= ROWS or cell(grid, c, r) in SOLID:
            return None
    return (c, r)


def reachable(lv):
    grid, start, exitb, golds, guards = parse(lv)
    for r in range(0, exitb[1] + 1):
        if grid[r][exitb[0]] == '.':
            grid[r][exitb[0]] = 'H'
    seen, stack = set(), []
    s = fall(grid, *start)
    if s:
        stack.append(s)
    while stack:
        c, r = stack.pop()
        if (c, r) in seen:
            continue
        seen.add((c, r))
        here = cell(grid, c, r)
        for dc in (-1, 1):
            nc = c + dc
            if cell(grid, nc, r) in SOLID:
                continue
            n = fall(grid, nc, r)
            if n:
                stack.append(n)
            if cell(grid, nc, r + 1) == '#' and cell(grid, nc, r) == '.':
                n = fall(grid, nc, r + 1)
                if n:
                    stack.append(n)
                if cell(grid, nc, r + 2) not in SOLID:
                    n = fall(grid, nc, r + 2)
                    if n:
                        stack.append(n)
        if here == 'H' or cell(grid, c, r + 1) == 'H':
            if cell(grid, c, r - 1) not in SOLID:
                stack.append((c, r - 1))
            if cell(grid, c, r + 1) == 'H':
                stack.append((c, r + 1))
        if here == '-':
            n = fall(grid, c, r + 1)
            if n:
                stack.append(n)
    return seen, start, exitb, golds, guards


ok = True
for i, lv in enumerate(LEVELS, 1):
    grid, start, exitb, golds, guards = parse(lv)
    shaft = all(grid[r][exitb[0]] == '.' for r in range(exitb[1]))
    seen, *_ = reachable(lv)
    miss = [g for g in golds if g not in seen
            and (g[0] - 1, g[1]) not in seen
            and (g[0] + 1, g[1]) not in seen]
    exit_ok = exitb in seen or (exitb[0], 0) in seen
    print("fase %2d: ouro=%d guardas=%d saida=%s coluna-livre=%s "
          "inicio=%s ouro-isolado=%s" %
          (i, len(golds), len(guards), exit_ok, shaft,
           start in seen, miss))
    if miss or not exit_ok or not shaft or start not in seen:
        ok = False
print("VALIDADOR DE FASES:", "OK (16/16)" if ok else "FALHOU")
sys.exit(0 if ok else 1)
