#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""The river choice on made-up rivers, and the biome names' merge rule. Needs no source archive."""
import unittest
import zlib

import biome_names
import main_rivers as rivers
import river_file


def row(item, rank, *line, kind='River', name='', source='1'):
    return ({'FEATURECLA': kind, 'SCALERANK': str(rank), 'WIKIDATAID': item, 'NAME': name or item,
             'NAME_EN': name or item, 'NE_ID': source}, [list(line)])


def coast(*line):
    return rivers.shore([({}, [list(line)])], rivers.SHORE_KM)


class Rivers(unittest.TestCase):
    # A river from the sea at longitude 0: two parts 0.5 km apart, a lake line, then a small headwater.
    source = [row('Q1', 2, (0, 0), (1, 0)), row('Q1', 5, (1.0045, 0), (2, 0)),
              row('Q1', 5, (2, 0), (3, 0), kind='Lake Centerline'), row('Q2', 6, (3, 0), (4, 0)),
              row('Q3', 2, (1, 5), (1, 0)), row('Q4', 1, (0, 1), (1, 1), kind='Canal')]

    def setUp(self):
        self.parts = rivers.river_parts(self.source)
        self.touching = rivers.joints(self.parts)
        self.sea = coast((0, -1), (0, 1))

    def test_canals_are_left_out_and_lakes_keep_their_class(self):
        self.assertEqual([p['class'] for p in self.parts], ['river', 'river', 'lake', 'river', 'river'])

    def test_a_river_is_taken_whole(self):
        self.assertEqual(rivers.whole_rivers(self.parts, self.touching, 2), {0, 1, 2, 4})

    def test_a_small_gap_joins_and_a_larger_one_does_not(self):
        self.assertEqual(len(rivers.systems(self.parts, self.touching, {0, 1})), 1)
        apart = rivers.river_parts([row('Q1', 2, (0, 0), (1, 0)), row('Q1', 2, (1.02, 0), (2, 0))])
        self.assertEqual(len(rivers.systems(apart, rivers.joints(apart), {0, 1})), 2)

    def test_the_same_item_elsewhere_is_another_river(self):
        parts = rivers.river_parts([row('Q1', 2, (0, 0), (1, 0)), row('Q1', 6, (50, 0), (51, 0))])
        self.assertEqual(rivers.whole_rivers(parts, rivers.joints(parts), 2), {0})

    def test_a_tributary_brings_the_river_it_needs_to_reach_the_sea(self):
        parts = rivers.river_parts([row('Q1', 2, (1, 5), (1, 0)), row('Q2', 6, (0, 0), (1, 0), (2, 0)),
                                    row('Q3', 6, (1, 5), (1, 6))])
        touching = rivers.joints(parts)
        self.assertEqual(rivers.whole_rivers(parts, touching, 2), {0})
        chosen = rivers.whole_rivers(parts, touching, 2, self.sea)
        self.assertLessEqual({0, 1}, chosen)
        self.assertTrue(rivers.ends(parts, touching, chosen, self.sea, coast((90, 0), (90, 1)))['sea'])

    def test_simplifying_keeps_the_ends_and_the_meeting_points(self):
        line = [(0, 0), (1, .001), (2, 0), (3, 1)]
        self.assertEqual(rivers.simplify(line, .05), [(0, 0), (2, 0), (3, 1)])
        self.assertEqual(rivers.simplify(line, .05, {1}), line)
        parts = rivers.river_parts([row('Q1', 2, *line), row('Q2', 2, (1, 1), (1, .001))])
        self.assertEqual(rivers.meeting_points(parts, rivers.joints(parts)), [{1}, set()])

    def test_deltas_cross_the_date_line(self):
        line = rivers.quantize([(179.9, 0), (-179.9, 0)])
        size = rivers.encodings([line])
        self.assertEqual((size['points'], size['as_gatl']), (2, 12))
        self.assertLess(size['as_deltas'], 12)


class RiverFile(unittest.TestCase):
    def test_the_layout_is_the_one_test_rivers_cpp_reads(self):
        lines = [('river', [(32768, 16384), (36408, 16384)]), ('lake', [(36408, 16384), (36408, 20024)])]
        data = river_file.encode(lines, 'x')
        self.assertEqual(data.hex(), '4741544c01800000020000000400000001000000' '%s' % data[20:24].hex() +
                         '0300020004000200' '0080004038 8e0040388e0040388e384e'.replace(' ', '') + '78')
        self.assertEqual(int.from_bytes(data[20:24], 'little'), zlib.crc32(data[24:]))

    def test_what_the_reader_would_refuse_is_not_written(self):
        good = ('river', [(1, 1), (2, 2)])
        for lines, text in (([], 'x'), ([('river', [(1, 1)])], 'x'), ([good], 'a\0b'), ([good], 'x' * 4097)):
            with self.assertRaises(ValueError):
                river_file.encode(lines, text)


class Biomes(unittest.TestCase):
    def test_a_grid_of_biomes_merges_to_the_class_grid(self):
        builder = biome_names.module('tools/landclass-builder/build_landclasses.py')
        square = lambda west: [[(west, 0), (west + 2, 0), (west + 2, 2), (west, 2), (west, 0)]]
        source = [(7, 12, 'Mediterranean', square(0)), (3, 4, 'Temperate', square(1)),
                  (1, 11, 'N/A', square(10))]

        def records(_):
            for eco, number, name, parts in source:
                kind = builder.biome_class(number, name)
                if kind != builder.UNKNOWN:
                    yield eco, kind, parts

        merged = builder.biome_class
        builder.records = records
        cells, names = biome_names.biome_grid(builder, None)
        self.assertIs(builder.biome_class, merged)
        self.assertEqual(names, {12: 'Mediterranean', 4: 'Temperate'})
        at = lambda lon: cells[90 * 360 + 180 + lon]
        self.assertEqual([at(0), at(1), at(2), at(10)], [12, 4, 4, 0])  # smallest ECO_ID wins


if __name__ == '__main__':
    unittest.main()
