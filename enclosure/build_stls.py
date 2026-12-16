#!/usr/bin/env python3
"""Generate and strictly verify watertight 2-manifold binary STLs for Dottie enclosures."""

from __future__ import annotations

import math
import os
import struct
from typing import Callable, List, Sequence, Tuple

Vec2 = Tuple[float, float]
Vec3 = Tuple[float, float, float]
Tri = Tuple[Vec3, Vec3, Vec3]

BOLT_R = 21.2
BOLT_ANGLES_DEG = (50.0, 130.0, 230.0, 310.0)
PILOT_R = 1.425   # 2.85mm M3 self-tapping pilot
PILOT_DEPTH = 8.0


def sub3(a: Vec3, b: Vec3) -> Vec3:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross3(a: Vec3, b: Vec3) -> Vec3:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def dot3(a: Vec3, b: Vec3) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def norm3(v: Vec3) -> Vec3:
    ln = math.sqrt(dot3(v, v))
    if ln < 1e-12:
        return (0.0, 0.0, 1.0)
    return (v[0] / ln, v[1] / ln, v[2] / ln)


def poly_area_2d(pts: Sequence[Vec2]) -> float:
    area = 0.0
    n = len(pts)
    for i in range(n):
        x1, y1 = pts[i]
        x2, y2 = pts[(i + 1) % n]
        area += x1 * y2 - x2 * y1
    return 0.5 * area


def ensure_ccw(pts: Sequence[Vec2]) -> List[Vec2]:
    res = list(pts)
    if poly_area_2d(res) < 0.0:
        res.reverse()
    return res


def ensure_cw(pts: Sequence[Vec2]) -> List[Vec2]:
    res = list(pts)
    if poly_area_2d(res) > 0.0:
        res.reverse()
    return res


def circle_pts(cx: float, cy: float, r: float, segs: int = 36, ccw: bool = True) -> List[Vec2]:
    pts: List[Vec2] = []
    for i in range(segs):
        a = (2.0 * math.pi * i) / segs
        if not ccw:
            a = -a
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def rect_pts(cx: float, cy: float, w: float, h: float, ccw: bool = True) -> List[Vec2]:
    hw, hh = w * 0.5, h * 0.5
    pts = [(cx - hw, cy - hh), (cx + hw, cy - hh), (cx + hw, cy + hh), (cx - hw, cy + hh)]
    return ensure_ccw(pts) if ccw else ensure_cw(pts)


def point_in_tri_2d(p: Vec2, a: Vec2, b: Vec2, c: Vec2) -> bool:
    def sgn(p1: Vec2, p2: Vec2, p3: Vec2) -> float:
        return (p1[0] - p3[0]) * (p2[1] - p3[1]) - (p2[0] - p3[0]) * (p1[1] - p3[1])

    d1 = sgn(p, a, b)
    d2 = sgn(p, b, c)
    d3 = sgn(p, c, a)
    has_neg = (d1 < -1e-9) or (d2 < -1e-9) or (d3 < -1e-9)
    has_pos = (d1 > 1e-9) or (d2 > 1e-9) or (d3 > 1e-9)
    return not (has_neg and has_pos)


def seg_intersect_proper(a: Vec2, b: Vec2, c: Vec2, d: Vec2) -> bool:
    def ccw_val(p1: Vec2, p2: Vec2, p3: Vec2) -> float:
        return (p2[0] - p1[0]) * (p3[1] - p1[1]) - (p2[1] - p1[1]) * (p3[0] - p1[0])

    d1 = ccw_val(c, d, a)
    d2 = ccw_val(c, d, b)
    d3 = ccw_val(a, b, c)
    d4 = ccw_val(a, b, d)
    return ((d1 > 1e-9 and d2 < -1e-9) or (d1 < -1e-9 and d2 > 1e-9)) and (
        (d3 > 1e-9 and d4 < -1e-9) or (d3 < -1e-9 and d4 > 1e-9)
    )


def merge_holes_into_outer(outer_ccw: List[Vec2], holes_cw: List[List[Vec2]]) -> List[Vec2]:
    """Merge CW holes into a CCW outer polygon using visibility bridges."""
    poly = list(outer_ccw)
    sorted_holes = sorted(
        [ensure_cw(h) for h in holes_cw],
        key=lambda h: max(p[0] for p in h),
        reverse=True,
    )

    def dist2(p: Vec2, q: Vec2) -> float:
        return (p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2

    def point_on_seg(p: Vec2, a: Vec2, b: Vec2) -> bool:
        cross = (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
        if abs(cross) > 1e-7:
            return False
        dot = (p[0] - a[0]) * (b[0] - a[0]) + (p[1] - a[1]) * (b[1] - a[1])
        return -1e-7 <= dot <= dist2(a, b) + 1e-7

    for h_pos, hole in enumerate(sorted_holes):
        h_order = sorted(range(len(hole)), key=lambda i: (hole[i][0], hole[i][1]), reverse=True)
        chosen_h = h_order[0]
        chosen_o = 0
        found = False

        for h_idx in h_order:
            hp = hole[h_idx]
            candidates = sorted(range(len(poly)), key=lambda i: dist2(poly[i], hp))
            for o_idx in candidates:
                op = poly[o_idx]
                if dist2(hp, op) < 1e-10:
                    continue
                blocked = False
                for k in range(len(poly)):
                    p1, p2 = poly[k], poly[(k + 1) % len(poly)]
                    if k == o_idx or (k + 1) % len(poly) == o_idx:
                        continue
                    if seg_intersect_proper(hp, op, p1, p2) or point_on_seg(p1, hp, op):
                        blocked = True
                        break
                if blocked:
                    continue
                for rem_idx in range(h_pos, len(sorted_holes)):
                    rh = sorted_holes[rem_idx]
                    for k in range(len(rh)):
                        p1, p2 = rh[k], rh[(k + 1) % len(rh)]
                        if rem_idx == h_pos and (k == h_idx or (k + 1) % len(rh) == h_idx):
                            continue
                        if seg_intersect_proper(hp, op, p1, p2) or point_on_seg(p1, hp, op):
                            blocked = True
                            break
                    if blocked:
                        break
                if not blocked:
                    chosen_h = h_idx
                    chosen_o = o_idx
                    found = True
                    break
            if found:
                break

        if not found:
            raise RuntimeError("Could not find unblocked bridge for hole")

        reordered_hole = hole[chosen_h:] + hole[:chosen_h]
        poly = (
            poly[: chosen_o + 1]
            + reordered_hole
            + [reordered_hole[0], poly[chosen_o]]
            + poly[chosen_o + 1 :]
        )

    return poly


def ear_clip_triangulate(poly_in: Sequence[Vec2]) -> List[Tuple[int, int, int]]:
    """Ear-clipping triangulation returning index triples into poly_in."""
    n = len(poly_in)
    if n < 3:
        return []
    indices = list(range(n))
    tris: List[Tuple[int, int, int]] = []
    guard = 0
    max_guard = n * n * 2

    while len(indices) > 3 and guard < max_guard:
        guard += 1
        clipped = False
        m = len(indices)
        for i in range(m):
            i_prev = indices[(i - 1) % m]
            i_curr = indices[i]
            i_next = indices[(i + 1) % m]
            a, b, c = poly_in[i_prev], poly_in[i_curr], poly_in[i_next]
            cross = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            if cross <= 1e-10:
                continue

            contains = False
            for j in range(m):
                idx = indices[j]
                if idx in (i_prev, i_curr, i_next):
                    continue
                p = poly_in[idx]
                if (abs(p[0] - a[0]) < 1e-9 and abs(p[1] - a[1]) < 1e-9) or \
                   (abs(p[0] - b[0]) < 1e-9 and abs(p[1] - b[1]) < 1e-9) or \
                   (abs(p[0] - c[0]) < 1e-9 and abs(p[1] - c[1]) < 1e-9):
                    continue
                if point_in_tri_2d(p, a, b, c):
                    contains = True
                    break

            if not contains:
                tris.append((i_prev, i_curr, i_next))
                del indices[i]
                clipped = True
                break

        if not clipped:
            for i in range(m):
                i_prev = indices[(i - 1) % m]
                i_curr = indices[i]
                i_next = indices[(i + 1) % m]
                a, b, c = poly_in[i_prev], poly_in[i_curr], poly_in[i_next]
                cross = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
                if cross >= -1e-7:
                    tris.append((i_prev, i_curr, i_next))
                    del indices[i]
                    clipped = True
                    break
            if not clipped:
                raise RuntimeError("Ear clipping stalled")

    if len(indices) == 3:
        a, b, c = poly_in[indices[0]], poly_in[indices[1]], poly_in[indices[2]]
        cross = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(cross) > 1e-10:
            tris.append((indices[0], indices[1], indices[2]))
    return tris


def extrude_2d(
    outer_ccw: List[Vec2],
    holes_cw: List[List[Vec2]],
    z0: float,
    z1: float,
    axis: str = "z",
) -> List[Tri]:
    """Extrude a 2D CCW outer polygon + CW holes from z0 to z1 along 'z' or 'x'."""
    outer = ensure_ccw(outer_ccw)
    holes = [ensure_cw(h) for h in holes_cw]
    merged = merge_holes_into_outer(outer, holes)
    cap_tris = ear_clip_triangulate(merged)

    def to3(p: Vec2, d: float) -> Vec3:
        if axis == "x":
            return (d, p[0], p[1])
        return (p[0], p[1], d)

    tris: List[Tri] = []
    for i0, i1, i2 in cap_tris:
        p0, p1, p2 = merged[i0], merged[i1], merged[i2]
        a2 = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0])
        if abs(a2) <= 1e-10:
            continue
        tris.append((to3(p0, z1), to3(p1, z1), to3(p2, z1)))
        tris.append((to3(p0, z0), to3(p2, z0), to3(p1, z0)))

    for loop in [outer] + holes:
        n = len(loop)
        for i in range(n):
            a = loop[i]
            b = loop[(i + 1) % n]
            a0, b0 = to3(a, z0), to3(b, z0)
            a1, b1 = to3(a, z1), to3(b, z1)
            tris.append((a0, b0, b1))
            tris.append((a0, b1, a1))

    return tris


def build_profile_shell(
    rings: Sequence[Tuple[float, Callable[[float], float], Callable[[float], float]]],
    n_seg: int = 128,
    cap_rear: bool = True,
) -> Tuple[List[Tri], List[Vec3], List[Vec3]]:
    """
    Build a watertight annular shell from Z-rings ordered front-to-back (increasing z).
    Returns (tris, rear_outer_loop, rear_inner_loop).
    """
    thetas = [(2.0 * math.pi * i) / n_seg for i in range(n_seg)]
    m = len(rings)

    outer_loops: List[List[Vec3]] = []
    inner_loops: List[List[Vec3]] = []
    for z, r_out_fn, r_in_fn in rings:
        o_ring: List[Vec3] = []
        i_ring: List[Vec3] = []
        for th in thetas:
            ro = r_out_fn(th)
            ri = r_in_fn(th)
            if ro <= ri + 0.2:
                raise ValueError(f"Wall too thin at z={z}, theta={th}: ro={ro}, ri={ri}")
            c, s = math.cos(th), math.sin(th)
            o_ring.append((ro * c, ro * s, z))
            i_ring.append((ri * c, ri * s, z))
        outer_loops.append(o_ring)
        inner_loops.append(i_ring)

    tris: List[Tri] = []

    for j in range(m - 1):
        r0, r1 = outer_loops[j], outer_loops[j + 1]
        for i in range(n_seg):
            ni = (i + 1) % n_seg
            tris.append((r0[i], r0[ni], r1[ni]))
            tris.append((r0[i], r1[ni], r1[i]))

    for j in range(m - 1):
        r0, r1 = inner_loops[j], inner_loops[j + 1]
        for i in range(n_seg):
            ni = (i + 1) % n_seg
            tris.append((r0[i], r1[ni], r0[ni]))
            tris.append((r0[i], r1[i], r1[ni]))

    # Front cap (z = rings[0].z, normal -Z)
    fo, fi = outer_loops[0], inner_loops[0]
    for i in range(n_seg):
        ni = (i + 1) % n_seg
        tris.append((fi[i], fi[ni], fo[ni]))
        tris.append((fi[i], fo[ni], fo[i]))

    bo, bi = outer_loops[-1], inner_loops[-1]
    if cap_rear:
        for i in range(n_seg):
            ni = (i + 1) % n_seg
            tris.append((bo[i], bo[ni], bi[ni]))
            tris.append((bo[i], bi[ni], bi[i]))

    return tris, bo, bi


def validate_mesh(name: str, tris: Sequence[Tri]) -> None:
    if not tris:
        raise AssertionError(f"{name}: empty mesh")

    def qv(v: Vec3) -> Tuple[int, int, int]:
        return (round(v[0] * 10000), round(v[1] * 10000), round(v[2] * 10000))

    edge_counts = {}
    signed_vol = 0.0
    xs: List[float] = []
    ys: List[float] = []
    zs: List[float] = []

    for a, b, c in tris:
        n = cross3(sub3(b, a), sub3(c, a))
        area2 = math.sqrt(dot3(n, n))
        if area2 <= 1e-8:
            raise AssertionError(f"{name}: degenerate triangle {a}, {b}, {c}")
        signed_vol += dot3(a, cross3(b, c)) / 6.0

        qa, qb, qc = qv(a), qv(b), qv(c)
        for u, v in ((qa, qb), (qb, qc), (qc, qa)):
            edge_counts[(u, v)] = edge_counts.get((u, v), 0) + 1

        for p in (a, b, c):
            xs.append(p[0])
            ys.append(p[1])
            zs.append(p[2])

    open_edges = 0
    non_manifold = 0
    for (u, v), cnt in edge_counts.items():
        if cnt != 1:
            non_manifold += 1
        if edge_counts.get((v, u), 0) != 1:
            open_edges += 1

    if open_edges != 0 or non_manifold != 0:
        raise AssertionError(
            f"{name}: not watertight 2-manifold (open_edges={open_edges}, non_manifold={non_manifold})"
        )
    if signed_vol <= 0.0:
        raise AssertionError(f"{name}: inverted/zero volume ({signed_vol})")

    dx, dy, dz = max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs)
    print(
        f"[OK] {name:22s} | tris={len(tris):6d} | size=({dx:5.1f} x {dy:5.1f} x {dz:5.1f}) mm | vol={signed_vol/1000.0:6.2f} cm3"
    )


def write_binary_stl(path: str, tris: Sequence[Tri], header_text: str) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    header = header_text.encode("ascii", errors="ignore")[:80].ljust(80, b" ")
    with open(path, "wb") as f:
        f.write(header)
        f.write(struct.pack("<I", len(tris)))
        for a, b, c in tris:
            nx, ny, nz = norm3(cross3(sub3(b, a), sub3(c, a)))
            f.write(
                struct.pack(
                    "<12fH",
                    nx, ny, nz,
                    a[0], a[1], a[2],
                    b[0], b[1], b[2],
                    c[0], c[1], c[2],
                    0,
                )
            )


def r_keyhole(th: float, r_circ: float, tab_hw: float, tab_reach: float) -> float:
    """Circular pocket centered at (0,0) merged with an asymmetric -Y rectangular pin-tab recess."""
    s = math.sin(th)
    if s >= -1e-6:
        return r_circ
    c = abs(math.cos(th))
    r_x = tab_hw / c if c > 1e-6 else 1e6
    r_y = tab_reach / (-s)
    return max(r_circ, min(r_x, r_y))


def r_screw_bosses(base_r: float, th: float, depth: float) -> float:
    """4 internal M3 screw bosses centered at 50, 130, 230, 310 deg (21 deg span)."""
    if depth <= 0.0:
        return base_r
    half_rad = math.radians(10.5)
    trans = math.radians(2.5)
    for deg in BOLT_ANGLES_DEG:
        ba = math.radians(deg)
        d = abs((th - ba + math.pi) % (2.0 * math.pi) - math.pi)
        if d <= half_rad:
            return base_r - depth
        if d < half_rad + trans:
            t = 0.5 * (1.0 + math.cos(math.pi * (d - half_rad) / trans))
            return base_r - depth * t
    return base_r


def build_body_with_screw_bosses(
    rings: Sequence[Tuple[float, Callable[[float], float], Callable[[float], float]]],
    z_rear: float,
    n_seg: int = 128,
) -> List[Tri]:
    tris, bo, bi = build_profile_shell(rings, n_seg=n_seg, cap_rear=False)

    outer_ccw = [(p[0], p[1]) for p in bo]
    inner_cw = list(reversed([(p[0], p[1]) for p in bi]))

    pilot_holes_cw: List[List[Vec2]] = []
    for deg in BOLT_ANGLES_DEG:
        rad = math.radians(deg)
        cx, cy = BOLT_R * math.cos(rad), BOLT_R * math.sin(rad)
        pilot_holes_cw.append(circle_pts(cx, cy, PILOT_R, segs=20, ccw=False))

    merged = merge_holes_into_outer(outer_ccw, [inner_cw] + pilot_holes_cw)
    rear_tris = ear_clip_triangulate(merged)
    for i0, i1, i2 in rear_tris:
        p0, p1, p2 = merged[i0], merged[i1], merged[i2]
        a2 = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0])
        if abs(a2) <= 1e-10:
            continue
        tris.append(((p0[0], p0[1], z_rear), (p1[0], p1[1], z_rear), (p2[0], p2[1], z_rear)))

    z_bot = z_rear - PILOT_DEPTH
    for hloop in pilot_holes_cw:
        m = len(hloop)
        for i in range(m):
            a = hloop[i]
            b = hloop[(i + 1) % m]
            a0, b0 = (a[0], a[1], z_bot), (b[0], b[1], z_bot)
            a1, b1 = (a[0], a[1], z_rear), (b[0], b[1], z_rear)
            tris.append((a0, b0, b1))
            tris.append((a0, b1, a1))

        # Blind bottom disk at z_bot (normal +Z facing toward rear opening)
        bot_tris = ear_clip_triangulate(list(reversed(hloop)))
        rev = list(reversed(hloop))
        for i0, i1, i2 in bot_tris:
            p0, p1, p2 = rev[i0], rev[i1], rev[i2]
            a2 = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0])
            if abs(a2) <= 1e-10:
                continue
            tris.append(((p0[0], p0[1], z_bot), (p1[0], p1[1], z_bot), (p2[0], p2[1], z_bot)))

    return tris


def build_128_body() -> List[Tri]:
    r_view = 32.8 * 0.5
    r_bezel = 67.0 * 0.5
    r_barrel_out = 51.7 * 0.5
    r_barrel_in = 46.8 * 0.5
    r_pcb_circ = 39.4 * 0.5
    tab_hw = 29.0 * 0.5
    tab_reach = 27.8

    def r_disp_pocket(th: float) -> float:
        return r_keyhole(th, r_pcb_circ, tab_hw, tab_reach)

    def r_pin_bay(th: float) -> float:
        return r_keyhole(th, r_barrel_in, tab_hw, tab_reach)

    def r_bore_with_rails(th: float) -> float:
        r = r_barrel_in
        for ra in (0.0, math.pi):
            d = abs((th - ra + math.pi) % (2.0 * math.pi) - math.pi)
            if 0.15 < d < 0.27:
                r = min(r, r_barrel_in - 2.2)
        return r

    rings = [
        (0.0,   lambda _: r_bezel - 1.2, lambda _: r_view + 1.1),
        (2.0,   lambda _: r_bezel,       lambda _: r_view),
        (2.4,   lambda _: r_bezel,       lambda _: r_view),
        (2.45,  lambda _: r_bezel,       r_disp_pocket),
        (6.8,   lambda _: r_bezel,       r_disp_pocket),
        (6.85,  lambda _: r_bezel,       r_pin_bay),
        (14.0,  lambda _: r_bezel,       r_pin_bay),
        (22.0,  lambda _: r_bezel,       lambda _: r_barrel_in),
        (22.05, lambda _: r_barrel_out,  lambda _: r_barrel_in),
        (22.5,  lambda _: r_barrel_out,  lambda _: r_barrel_in),
        (24.7,  lambda _: r_barrel_out,  r_bore_with_rails),
        (60.4,  lambda _: r_barrel_out,  r_bore_with_rails),
        (65.6,  lambda _: r_barrel_out,  lambda th: r_screw_bosses(r_barrel_in, th, 5.2)),
        (74.0,  lambda _: r_barrel_out,  lambda th: r_screw_bosses(r_barrel_in, th, 5.2)),
    ]
    return build_body_with_screw_bosses(rings, z_rear=74.0, n_seg=128)


def build_128_pcb_sled() -> List[Tri]:
    outer = ensure_ccw([
        (-16.8, -10.5), (16.8, -10.5),
        (16.8, -2.95),  (22.85, -2.95),
        (23.12, -1.80), (23.12, 1.80),
        (22.85, 2.95),  (17.5, 2.95),
        (17.5, 8.8),    (-17.5, 8.8),
        (-17.5, 2.95),  (-22.85, 2.95),
        (-23.12, 1.80), (-23.12, -1.80),
        (-22.85, -2.95), (-16.8, -2.95),
    ])
    esp_bay = ensure_cw([
        (-14.6, -8.2), (-14.6, 6.4),
        (14.6, 6.4),   (14.6, -8.2),
    ])
    return extrude_2d(outer, [esp_bay], 0.0, 57.6, axis="z")


def make_tab_ring(center_deg: float, half_deg: float, r_in: float, r_out: float, n_arc: int = 10) -> List[Vec2]:
    """Return a CCW 2D ring for an alignment tab sector."""
    a0 = math.radians(center_deg - half_deg)
    a1 = math.radians(center_deg + half_deg)
    pts: List[Vec2] = []
    for i in range(n_arc + 1):
        a = a0 + (a1 - a0) * (i / n_arc)
        pts.append((r_out * math.cos(a), r_out * math.sin(a)))
    for i in range(n_arc, -1, -1):
        a = a0 + (a1 - a0) * (i / n_arc)
        pts.append((r_in * math.cos(a), r_in * math.sin(a)))
    return ensure_ccw(pts)


def build_screw_rear_cap(port_holes: List[List[Vec2]]) -> List[Tri]:
    """
    Build a watertight 2-manifold flush M3 screw rear cap:
    - Base disk z = 0..4.0mm, OD 51.7mm (0.6mm bottom chamfer)
    - 4x flush M3 countersunk/counterbored holes at BOLT_R, BOLT_ANGLES_DEG
    - 4x self-centering alignment tabs z = 4.0..9.5mm at 0, 90, 180, 270 deg
    """
    n_seg = 128
    r_outer = 51.7 * 0.5
    r_chamf_bot = r_outer - 0.6
    cap_t = 4.0
    tab_h = 5.5
    r_tab_in = 20.7
    r_tab_out = 23.1
    r_tab_chamf = 22.4

    outer_bot_ccw = circle_pts(0.0, 0.0, r_chamf_bot, segs=n_seg, ccw=True)
    outer_top_ccw = circle_pts(0.0, 0.0, r_outer, segs=n_seg, ccw=True)
    ports_cw = [ensure_cw(h) for h in port_holes]

    # 4x stepped M3 screw holes: z=0..1.5 (r=3.0), z=1.5..2.8 (3.0->1.7), z=2.8..4.0 (r=1.7)
    screw_cb_cw: List[List[Vec2]] = []
    screw_clr_cw: List[List[Vec2]] = []
    for deg in BOLT_ANGLES_DEG:
        rad = math.radians(deg)
        cx, cy = BOLT_R * math.cos(rad), BOLT_R * math.sin(rad)
        screw_cb_cw.append(circle_pts(cx, cy, 3.0, segs=20, ccw=False))
        screw_clr_cw.append(circle_pts(cx, cy, 1.7, segs=20, ccw=False))

    # 4x alignment tab sectors at 0, 90, 180, 270 deg
    tab_specs = ((0.0, 18.0), (90.0, 16.0), (180.0, 18.0), (270.0, 16.0))
    tabs_base_ccw = [make_tab_ring(deg, hdeg, r_tab_in, r_tab_out) for deg, hdeg in tab_specs]
    tabs_top_ccw = [make_tab_ring(deg, hdeg, r_tab_in, r_tab_chamf) for deg, hdeg in tab_specs]
    tabs_base_cw = [list(reversed(t)) for t in tabs_base_ccw]

    tris: List[Tri] = []

    # 1. Bottom face (z = 0.0, normal -Z)
    bot_merged = merge_holes_into_outer(outer_bot_ccw, ports_cw + screw_cb_cw)
    for i0, i1, i2 in ear_clip_triangulate(bot_merged):
        p0, p1, p2 = bot_merged[i0], bot_merged[i1], bot_merged[i2]
        a2 = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0])
        if abs(a2) <= 1e-10:
            continue
        tris.append(((p0[0], p0[1], 0.0), (p2[0], p2[1], 0.0), (p1[0], p1[1], 0.0)))

    # 2. Top base face (z = cap_t, normal +Z) with ports, clearance screw holes, and tab footprints
    top_merged = merge_holes_into_outer(outer_top_ccw, ports_cw + screw_clr_cw + tabs_base_cw)
    for i0, i1, i2 in ear_clip_triangulate(top_merged):
        p0, p1, p2 = top_merged[i0], top_merged[i1], top_merged[i2]
        a2 = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0])
        if abs(a2) <= 1e-10:
            continue
        tris.append(((p0[0], p0[1], cap_t), (p1[0], p1[1], cap_t), (p2[0], p2[1], cap_t)))

    # 3. Outer perimeter wall (z=0.0 -> 0.6 chamfer, then 0.6 -> cap_t)
    for i in range(n_seg):
        ni = (i + 1) % n_seg
        b0, b1 = outer_bot_ccw[i], outer_bot_ccw[ni]
        t0, t1 = outer_top_ccw[i], outer_top_ccw[ni]
        tris.append(((b0[0], b0[1], 0.0), (b1[0], b1[1], 0.0), (t1[0], t1[1], 0.6)))
        tris.append(((b0[0], b0[1], 0.0), (t1[0], t1[1], 0.6), (t0[0], t0[1], 0.6)))
        tris.append(((t0[0], t0[1], 0.6), (t1[0], t1[1], 0.6), (t1[0], t1[1], cap_t)))
        tris.append(((t0[0], t0[1], 0.6), (t1[0], t1[1], cap_t), (t0[0], t0[1], cap_t)))

    # 4. Port hole walls (z = 0.0 .. cap_t)
    for hloop in ports_cw:
        m = len(hloop)
        for i in range(m):
            a, b = hloop[i], hloop[(i + 1) % m]
            a0, b0 = (a[0], a[1], 0.0), (b[0], b[1], 0.0)
            a1, b1 = (a[0], a[1], cap_t), (b[0], b[1], cap_t)
            tris.append((a0, b0, b1))
            tris.append((a0, b1, a1))

    # 5. Stepped screw hole walls
    for cb_loop, clr_loop in zip(screw_cb_cw, screw_clr_cw):
        m = len(cb_loop)
        for i in range(m):
            ni = (i + 1) % m
            c0, c1 = cb_loop[i], cb_loop[ni]
            k0, k1 = clr_loop[i], clr_loop[ni]
            # z = 0.0 .. 1.5 (r = 3.0)
            tris.append(((c0[0], c0[1], 0.0), (c1[0], c1[1], 0.0), (c1[0], c1[1], 1.5)))
            tris.append(((c0[0], c0[1], 0.0), (c1[0], c1[1], 1.5), (c0[0], c0[1], 1.5)))
            # z = 1.5 .. 2.8 (45-deg cone 3.0 -> 1.7)
            tris.append(((c0[0], c0[1], 1.5), (c1[0], c1[1], 1.5), (k1[0], k1[1], 2.8)))
            tris.append(((c0[0], c0[1], 1.5), (k1[0], k1[1], 2.8), (k0[0], k0[1], 2.8)))
            # z = 2.8 .. cap_t (r = 1.7)
            tris.append(((k0[0], k0[1], 2.8), (k1[0], k1[1], 2.8), (k1[0], k1[1], cap_t)))
            tris.append(((k0[0], k0[1], 2.8), (k1[0], k1[1], cap_t), (k0[0], k0[1], cap_t)))

    # 6. Alignment tabs: z = cap_t -> cap_t + 4.7 (vertical) -> cap_t + 5.5 (chamfered top)
    z_mid = cap_t + tab_h - 0.8
    z_top = cap_t + tab_h
    for base_ccw, top_ccw in zip(tabs_base_ccw, tabs_top_ccw):
        m = len(base_ccw)
        for i in range(m):
            ni = (i + 1) % m
            b0, b1 = base_ccw[i], base_ccw[ni]
            t0, t1 = top_ccw[i], top_ccw[ni]
            # Lower vertical segment
            tris.append(((b0[0], b0[1], cap_t), (b1[0], b1[1], cap_t), (b1[0], b1[1], z_mid)))
            tris.append(((b0[0], b0[1], cap_t), (b1[0], b1[1], z_mid), (b0[0], b0[1], z_mid)))
            # Upper chamfered segment
            tris.append(((b0[0], b0[1], z_mid), (b1[0], b1[1], z_mid), (t1[0], t1[1], z_top)))
            tris.append(((b0[0], b0[1], z_mid), (t1[0], t1[1], z_top), (t0[0], t0[1], z_top)))

        for i0, i1, i2 in ear_clip_triangulate(top_ccw):
            p0, p1, p2 = top_ccw[i0], top_ccw[i1], top_ccw[i2]
            a2 = (p1[0] - p0[0]) * (p2[1] - p0[1]) - (p1[1] - p0[1]) * (p2[0] - p0[0])
            if abs(a2) <= 1e-10:
                continue
            tris.append(((p0[0], p0[1], z_top), (p1[0], p1[1], z_top), (p2[0], p2[1], z_top)))

    return tris


def build_128_rear_cap() -> List[Tri]:
    holes: List[List[Vec2]] = []
    # USB cable slot (bottom)
    holes.append(rect_pts(0.0, -10.0, 12.0, 8.0, ccw=False))
    # MicroSD slot access (upper-left)
    holes.append(rect_pts(-5.5, 8.5, 14.0, 3.4, ccw=False))
    # MODE button: 3x6x5mm 2-pin DIP tact switch press-fit socket (6.3x3.8mm)
    holes.append(rect_pts(8.5, 8.5, 6.3, 3.8, ccw=False))
    # OBD2 UART / GPS pass-through (top, 5.5mm ID)
    holes.append(circle_pts(0.0, 14.2, 2.75, segs=24, ccw=False))
    # Acoustic vent slots
    for sy in (-2.5, 0.5, 3.5):
        holes.append(rect_pts(0.0, sy, 15.0, 1.6, ccw=False))
    return build_screw_rear_cap(holes)


def build_185_body() -> List[Tri]:
    r_view = 45.8 * 0.5
    r_bezel = 58.6 * 0.5
    r_pcb = 50.6 * 0.5
    r_barrel_out = 51.7 * 0.5
    r_barrel_in = 46.8 * 0.5

    rings = [
        (0.0,   lambda _: r_bezel - 1.2, lambda _: r_view + 1.1),
        (2.0,   lambda _: r_bezel,       lambda _: r_view),
        (2.2,   lambda _: r_bezel,       lambda _: r_view),
        (2.25,  lambda _: r_bezel,       lambda _: r_pcb),
        (10.95, lambda _: r_bezel,       lambda _: r_pcb),
        (11.0,  lambda _: r_bezel,       lambda _: r_pcb),
        (12.9,  lambda _: r_bezel,       lambda _: r_barrel_in),
        (12.95, lambda _: r_barrel_out,  lambda _: r_barrel_in),
        (24.8,  lambda _: r_barrel_out,  lambda _: r_barrel_in),
        (30.0,  lambda _: r_barrel_out,  lambda th: r_screw_bosses(r_barrel_in, th, 5.2)),
        (38.4,  lambda _: r_barrel_out,  lambda th: r_screw_bosses(r_barrel_in, th, 5.2)),
    ]
    return build_body_with_screw_bosses(rings, z_rear=38.4, n_seg=128)


def build_185_rear_cap() -> List[Tri]:
    holes: List[List[Vec2]] = []
    # USB-C right-angle slot (bottom)
    holes.append(rect_pts(0.0, -11.0, 12.0, 7.5, ccw=False))
    # OBD2 UART / GPS pass-through (top, 5.5mm ID)
    holes.append(circle_pts(0.0, 14.0, 2.75, segs=24, ccw=False))
    # 2030 Speaker acoustic grille slots
    for sy in (-4.5, -1.5, 1.5, 4.5):
        holes.append(rect_pts(0.0, sy, 20.0, 1.6, ccw=False))
    return build_screw_rear_cap(holes)


def build_dash_stand() -> List[Tri]:
    """Tool-free snap-in 282-deg C-clip cradle (51.2mm ID, 78-deg top opening, 12-deg tilt)."""
    r_in = 51.2 * 0.5
    r_out = 59.2 * 0.5
    tilt_rad = math.radians(12.0)
    depth = 23.5
    tan_t = math.tan(tilt_rad)
    flange_h = 4.5 / math.cos(tilt_rad)
    half_open = math.radians(39.0)

    def make_section(z_val: float) -> List[Vec2]:
        y_foot = -37.0 - z_val * tan_t
        pts: List[Vec2] = []
        a_top_l = math.pi * 0.5 + half_open
        a_top_r = math.pi * 0.5 - half_open
        r_mid = 0.5 * (r_in + r_out)

        pts.append((r_in * math.cos(a_top_l), r_in * math.sin(a_top_l)))
        pts.append((r_mid * math.cos(a_top_l - 0.04), r_mid * math.sin(a_top_l - 0.04)))
        pts.append((r_out * math.cos(a_top_l), r_out * math.sin(a_top_l)))

        n_arc = 36
        a_neck_l = math.radians(220.0)
        for i in range(1, n_arc + 1):
            a = a_top_l + (a_neck_l - a_top_l) * (i / n_arc)
            pts.append((r_out * math.cos(a), r_out * math.sin(a)))

        pts.append((-29.0, y_foot + flange_h))
        pts.append((-29.0, y_foot))
        pts.append((29.0, y_foot))
        pts.append((29.0, y_foot + flange_h))

        a_neck_r = math.radians(320.0)
        a_end_r = a_top_r + 2.0 * math.pi
        for i in range(n_arc + 1):
            a = a_neck_r + (a_end_r - a_neck_r) * (i / n_arc)
            pts.append((r_out * math.cos(a), r_out * math.sin(a)))

        pts.append((r_mid * math.cos(a_top_r + 0.04), r_mid * math.sin(a_top_r + 0.04)))
        pts.append((r_in * math.cos(a_top_r), r_in * math.sin(a_top_r)))

        a_in_l_cw = a_top_l - 2.0 * math.pi
        n_in = 64
        for i in range(1, n_in):
            a = a_top_r + (a_in_l_cw - a_top_r) * (i / n_in)
            pts.append((r_in * math.cos(a), r_in * math.sin(a)))

        return ensure_ccw(pts)

    sec0 = make_section(0.0)
    sec1 = make_section(depth)
    tris0 = ear_clip_triangulate(sec0)
    tris1 = ear_clip_triangulate(sec1)

    def xform(x: float, y: float, z: float) -> Vec3:
        c = math.cos(-tilt_rad)
        s = math.sin(-tilt_rad)
        ny = y * c - z * s
        nz = y * s + z * c
        return (x, nz, ny)

    tris: List[Tri] = []
    for i0, i1, i2 in tris0:
        a, b, c = sec0[i0], sec0[i1], sec0[i2]
        tris.append((xform(a[0], a[1], 0.0), xform(c[0], c[1], 0.0), xform(b[0], b[1], 0.0)))
    for i0, i1, i2 in tris1:
        a, b, c = sec1[i0], sec1[i1], sec1[i2]
        tris.append((xform(a[0], a[1], depth), xform(b[0], b[1], depth), xform(c[0], c[1], depth)))

    n = len(sec0)
    for i in range(n):
        ni = (i + 1) % n
        a0 = xform(sec0[i][0], sec0[i][1], 0.0)
        b0 = xform(sec0[ni][0], sec0[ni][1], 0.0)
        a1 = xform(sec1[i][0], sec1[i][1], depth)
        b1 = xform(sec1[ni][0], sec1[ni][1], depth)
        tris.append((a0, b0, b1))
        tris.append((a0, b1, a1))

    min_z = min(p[2] for tri in tris for p in tri)
    tris = [((a[0], a[1], a[2] - min_z), (b[0], b[1], b[2] - min_z), (c[0], c[1], c[2] - min_z)) for a, b, c in tris]

    sv = sum(dot3(a, cross3(b, c)) / 6.0 for a, b, c in tris)
    if sv < 0.0:
        tris = [(a, c, b) for a, b, c in tris]
    return tris


def verify_fit_clearances() -> None:
    """Mathematically verify PCB sled, screw bosses, alignment tabs & display clearances."""
    r_barrel_in = 46.8 * 0.5
    r_barrel_out = 51.7 * 0.5

    def r_bore_with_rails(th: float) -> float:
        r = r_barrel_in
        for ra in (0.0, math.pi):
            d = abs((th - ra + math.pi) % (2.0 * math.pi) - math.pi)
            if 0.15 < d < 0.27:
                r = min(r, r_barrel_in - 2.2)
        return r

    # 1. Sled perimeter vs body rails & screw bosses
    sled_pts = [
        (-16.8, -10.5), (16.8, -10.5),
        (16.8, -2.95),  (22.85, -2.95),
        (23.12, -1.80), (23.12, 1.80),
        (22.85, 2.95),  (17.5, 2.95),
        (17.5, 8.8),    (-17.5, 8.8),
        (-17.5, 2.95),  (-22.85, 2.95),
        (-23.12, 1.80), (-23.12, -1.80),
        (-22.85, -2.95), (-16.8, -2.95),
    ]
    min_sled_rail_clr = 1e9
    min_sled_boss_clr = 1e9
    min_boss_zone_clr = 1e9
    for i in range(len(sled_pts)):
        x0, y0 = sled_pts[i]
        x1, y1 = sled_pts[(i + 1) % len(sled_pts)]
        for k in range(32):
            u = k / 32.0
            x = x0 + (x1 - x0) * u
            y = y0 + (y1 - y0) * u
            rp = math.hypot(x, y)
            th = math.atan2(y, x)
            min_sled_rail_clr = min(min_sled_rail_clr, r_bore_with_rails(th) - rp)
            boss_clr = r_screw_bosses(r_barrel_in, th, 5.2) - rp
            min_sled_boss_clr = min(min_sled_boss_clr, boss_clr)
            for b_deg in BOLT_ANGLES_DEG:
                if abs((math.degrees(th) - b_deg + 180.0) % 360.0 - 180.0) <= 13.0:
                    min_boss_zone_clr = min(min_boss_zone_clr, boss_clr)
    assert 0.18 <= min_sled_rail_clr <= 0.35, f"Sled/rail clearance out of snug range: {min_sled_rail_clr:.3f}"
    assert min_sled_boss_clr >= 0.18, f"Sled/boss clearance too tight: {min_sled_boss_clr:.3f}"
    assert min_boss_zone_clr >= 1.00, f"Sled/boss-zone clearance too tight: {min_boss_zone_clr:.3f}"

    # 2. Screw boss & cap counterbore wall margins
    pilot_inner_wall = (BOLT_R - PILOT_R) - (r_barrel_in - 5.2)
    pilot_outer_wall = r_barrel_out - (BOLT_R + PILOT_R)
    cb_outer_wall = r_barrel_out - (BOLT_R + 3.0)
    assert pilot_inner_wall >= 1.50, f"Boss inner wall too thin: {pilot_inner_wall:.2f}"
    assert pilot_outer_wall >= 3.00, f"Boss outer wall too thin: {pilot_outer_wall:.2f}"
    assert cb_outer_wall >= 1.50, f"Cap counterbore outer rim too thin: {cb_outer_wall:.2f}"

    # 3. Alignment tabs clear barrel ID and clear all 4 screw bosses angularly
    tab_specs = ((0.0, 18.0), (90.0, 16.0), (180.0, 18.0), (270.0, 16.0))
    for t_deg, t_half in tab_specs:
        for b_deg in BOLT_ANGLES_DEG:
            ang_diff = abs((t_deg - b_deg + 180.0) % 360.0 - 180.0)
            gap_deg = ang_diff - (t_half + 13.0)
            assert gap_deg >= 8.0, f"Tab at {t_deg} too close to boss at {b_deg}: gap={gap_deg:.1f} deg"

    # 4. Axial clearances behind alignment tabs (5.5mm deep)
    tab_h = 5.5
    sled_axial_clr = (74.0 - tab_h) - (6.8 + 57.6)
    assert sled_axial_clr >= 4.0, f"Sled axial clearance too small: {sled_axial_clr:.2f}"
    assert (38.4 - tab_h - 12.9) >= 19.0, "185 rear speaker/wiring bay too short"

    # 5. 1.28" GC9A01 keyhole display pocket & Dupont clearance
    r_bezel = 67.0 * 0.5
    r_pcb_circ = 39.4 * 0.5
    tab_hw = 29.0 * 0.5
    tab_reach = 27.8
    min_disp_clr = 1e9
    for i in range(360):
        th = (2.0 * math.pi * i) / 360.0
        pkt_r = r_keyhole(th, r_pcb_circ, tab_hw, tab_reach)
        pcb_r = r_keyhole(th, 19.0, 13.5, 26.5)
        min_disp_clr = min(min_disp_clr, pkt_r - pcb_r)
        assert r_bezel - pkt_r >= 2.0, f"Bezel wall too thin at th={th:.2f}"
    assert min_disp_clr >= 0.69, f"Display pocket clearance too tight: {min_disp_clr:.3f}"

    pin_r = math.hypot(7.62, -24.5)
    t_clear = (r_keyhole(math.atan2(-24.5, 7.62), r_barrel_in, tab_hw, tab_reach) - pin_r) / (
        r_keyhole(math.atan2(-24.5, 7.62), r_barrel_in, tab_hw, tab_reach) - r_barrel_in
    )
    z_pin_clear = 14.0 + 8.0 * t_clear
    assert z_pin_clear >= 18.5, f"Header pin hits taper too early at z={z_pin_clear:.2f}"

    dup_th = math.atan2(-25.77, 8.89)
    dup_clr = r_keyhole(dup_th, r_barrel_in, tab_hw, tab_reach) - math.hypot(8.89, -25.77)
    assert dup_clr >= 1.5, f"Dupont housing corner too tight: {dup_clr:.3f}"

    print(
        f"[FIT OK] sled_rail>={min_sled_rail_clr:.2f}mm | sled_boss>={min_sled_boss_clr:.2f}mm | "
        f"pilot_wall={pilot_inner_wall:.2f}mm | cb_rim={cb_outer_wall:.2f}mm | "
        f"sled_axial={sled_axial_clr:.1f}mm | disp_pkt>={min_disp_clr:.2f}mm"
    )


def verify_generated_meshes(parts: Sequence[Tuple[str, Sequence[Tri]]]) -> None:
    part_map = {name: tris for name, tris in parts}

    stand_tris = part_map["dottie_dash_stand"]
    base_ys = [p[1] for tri in stand_tris for p in tri if p[2] <= 0.01]
    assert base_ys and (max(base_ys) - min(base_ys)) >= 20.0, "Dash stand Z=0 footprint not flat"

    for cap_name in ("dottie_128_rear_cap", "dottie_185_rear_cap"):
        max_r = max(math.hypot(p[0], p[1]) for tri in part_map[cap_name] for p in tri)
        assert max_r <= 51.701 * 0.5, f"{cap_name} OD {max_r * 2.0:.3f}mm exceeds 51.7mm"

    # Screw counterbores (r=3.0 at BOLT_R) must clear all port cutouts by >= 2.5mm
    ports_128 = [
        (0.0, -10.0, 6.0, 4.0),
        (-5.5, 8.5, 7.0, 1.7),
        (8.5, 8.5, 3.15, 1.9),
        (0.0, 14.2, 2.75, 2.75),
    ]
    ports_185 = [
        (0.0, -11.0, 6.0, 3.75),
        (0.0, 14.0, 2.75, 2.75),
    ]
    for deg in BOLT_ANGLES_DEG:
        bx = BOLT_R * math.cos(math.radians(deg))
        by = BOLT_R * math.sin(math.radians(deg))
        for px, py, hw, hh in ports_128 + ports_185:
            dx = max(0.0, abs(bx - px) - hw)
            dy = max(0.0, abs(by - py) - hh)
            dist = math.hypot(dx, dy) - 3.0
            assert dist >= 2.5, f"Screw counterbore at {deg} deg too close to port ({px},{py}): {dist:.2f}mm"


def main() -> None:
    verify_fit_clearances()
    out_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "stl")
    parts = [
        ("dottie_128_body", build_128_body()),
        ("dottie_128_pcb_sled", build_128_pcb_sled()),
        ("dottie_128_rear_cap", build_128_rear_cap()),
        ("dottie_185_body", build_185_body()),
        ("dottie_185_rear_cap", build_185_rear_cap()),
        ("dottie_dash_stand", build_dash_stand()),
    ]
    verify_generated_meshes(parts)
    for name, tris in parts:
        validate_mesh(name, tris)
        write_binary_stl(os.path.join(out_dir, f"{name}.stl"), tris, f"Dottie {name}")


if __name__ == "__main__":
    main()
