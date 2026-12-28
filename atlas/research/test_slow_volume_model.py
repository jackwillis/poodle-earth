#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
import math
import unittest

import slow_volume_model as model


def shown_tiles(lat0, lon0, fraction, level, tile):
    """Every tile with a cell centre well inside the window, by projecting all cells forward."""
    radius = fraction * model.HEIGHT
    s, c = math.sin(math.radians(lat0)), math.cos(math.radians(lat0))
    out = set()
    for row in range(180 * level):
        lat = math.radians((row + 0.5) / level - 90)
        for column in range(360 * level):
            lon = math.radians((column + 0.5) / level - 180 - lon0)
            z = math.sin(lat) * s + math.cos(lat) * c * math.cos(lon)
            x = radius * math.cos(lat) * math.sin(lon)
            y = radius * (math.sin(lat) * c - math.cos(lat) * s * math.cos(lon))
            if z > 0.35 and abs(x) < model.WIDTH / 2 - 8 and abs(y) < model.HEIGHT / 2 - 8:
                out.add((level, row // tile, column // tile))
    return out


class SlowVolumeModel(unittest.TestCase):
    def test_visible_tiles_match_a_forward_projection(self):
        for lat, lon, fraction, level in ((10, 10, 0.46, 1), (45, 179, 1.0, 2), (-80, -70, 1.0, 2)):
            seen = set(model.tiles_for(model.samples(lat, lon, fraction), level, 16))
            self.assertEqual(shown_tiles(lat, lon, fraction, level, 16) - seen, set())
            # Nothing behind the globe is sampled: every point is within 90 degrees of the middle.
            for a, b in model.samples(lat, lon, fraction)[::50]:
                a, b, m = math.radians(a), math.radians(b - lon), math.radians(lat)
                self.assertGreaterEqual(math.sin(a) * math.sin(m) +
                                        math.cos(a) * math.cos(m) * math.cos(b), -1e-9)

    def test_level_keeps_cells_small(self):
        self.assertEqual([model.level_for(f) for f in (0.46, 1.0, 2.0, 4.0, 8.0)], [1, 4, 8, 16, 16])

    def test_neighbours_share_a_seek(self):
        # 1 degree, 128-cell tiles: three tiles a row, so (0, 2) and (1, 0) are neighbours.
        self.assertEqual(model.seeks([(1, 0, 2), (1, 1, 0)], 128, "rows"), 1)
        self.assertEqual(model.seeks([(1, 0, 0), (1, 1, 0)], 128, "rows"), 2)
        self.assertEqual(model.seeks([(1, 0, 0), (2, 0, 1)], 128, "rows"), 2)
        self.assertEqual(model.seeks([], 128, "rows"), 0)
        self.assertEqual([model.morton(r, c) for r, c in ((0, 0), (0, 1), (1, 0), (1, 1), (0, 2))],
                         [0, 1, 2, 3, 4])

    def test_wait(self):
        one, two = (4, 0, 0), (4, 0, 2)
        tile_s = 64 * 64 * (0.4 / 600_000 + 290e-9)
        self.assertEqual(model.wait([], 64, "rows", "4x"), 0)
        self.assertAlmostEqual(model.wait([one], 64, "rows", "4x"), 0.15 + tile_s)
        self.assertAlmostEqual(model.wait([one, two], 64, "rows", "4x"), 0.30 + 2 * tile_s)
        self.assertAlmostEqual(model.wait([one, two], 64, "rows", "4x", True),
                               0.15 + 2 * tile_s + 64 * 64 * 0.4 / 600_000)

    def test_cache_drops_the_least_recently_used_tile_only(self):
        cache = model.Cache(2 * 16 * 16, 16)
        self.assertEqual(cache.want([1, 2]), [1, 2])
        self.assertEqual(cache.want([1]), [])
        self.assertEqual(cache.want([3]), [3])  # drops 2
        self.assertEqual(cache.want([1, 3]), [])
        self.assertEqual(cache.over, 0)
        self.assertEqual(cache.want([4, 5, 6]), [4, 5, 6])  # a view larger than the budget
        self.assertEqual((cache.over, len(cache.held)), (1, 3))

    def test_no_reads_while_moving_unless_asked(self):
        views = model.prepare(((0.0, 0, 0, 0.46), (0.4, 0, 90, 0.46)))
        self.assertEqual([v[0] for v in views], [True] + [False] * 5 + [True])
        self.assertEqual(model.run(views, 32, 1 << 20)["moving_seeks"], 0)
        self.assertGreater(model.run(views, 32, 1 << 20, while_moving=True)["moving_seeks"], 0)


if __name__ == "__main__":
    unittest.main()
