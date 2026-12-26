#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""The audit's geometry and the ranking policies on made-up places. Needs no source archive."""
import math
import unittest

import city_visibility as visibility
import coverage_audit as audit
import natural_earth_rank as natural_earth
import selection_policies as policies


def city(q, lon, lat, population, capital=False, zoom=5.0):
    return {'q': q, 'v': audit.vector(lon, lat), 'population': population, 'ne_capital': capital,
            'ne_zoom': zoom}


def order(name, cities):
    return [c['q'] for c in policies.POLICIES[name](cities, lambda c: c['population'])]


class Audit(unittest.TestCase):
    def test_distance(self):
        quarter = math.pi / 2 * audit.EARTH_KM
        self.assertAlmostEqual(audit.km(audit.vector(0, 0), audit.vector(90, 0)), quarter)
        self.assertAlmostEqual(audit.km(audit.vector(179, 0), audit.vector(-179, 0)), quarter / 45)
        self.assertAlmostEqual(audit.km(audit.vector(7, 7), audit.vector(7, 7)), 0, delta=.001)  # a metre

    def test_a_hole_is_outside(self):
        square = lambda r: [(-r, -r), (r, -r), (r, r), (-r, r), (-r, -r)]
        rings = [square(10), square(2)]
        self.assertTrue(audit.inside(5, 5, rings))
        self.assertFalse(audit.inside(0, 0, rings))
        self.assertFalse(audit.inside(11, 0, rings))

    def test_samples_stand_for_equal_areas(self):
        points = list(audit.sphere(20000))
        # The cap north of 30 degrees is a quarter of the sphere; the one north of 60, about 6.7%.
        self.assertAlmostEqual(sum(lat > 30 for _, lat in points) / 20000, .25, delta=.001)
        self.assertAlmostEqual(sum(0 < lon < 90 for lon, _ in points) / 20000, .25, delta=.005)

    def test_the_cause_of_a_gap(self):
        self.assertIn('limit', audit.cause(1, 5, {1: {}}))
        self.assertIn('or more', audit.cause(2, 1000000, {1: {}}))
        self.assertIn('under', audit.cause(None, 999999, {1: {}}))

    def test_it_reads_the_shipped_pack(self):
        pack = audit.cities((audit.ROOT / 'data/cities.gplc').read_bytes())
        self.assertEqual({c['q'] for c in pack} - set(audit.response_rows()), set())
        self.assertIn(('Berlin', 64), {(c['name'], c['q']) for c in pack})
        with self.assertRaises(ValueError):
            audit.cities((audit.ROOT / 'tests/data/cities-starter19.gplc').read_bytes())


class Policies(unittest.TestCase):
    # Two large neighbours, a smaller one beside them, and a small city far away.
    cities = [city(1, 0, 0, 100, zoom=3), city(2, 1, 0, 90, zoom=2), city(3, 2, 0, 80),
              city(4, 90, 0, 30, capital=True, zoom=4)]

    def test_combined_orders(self):
        # Natural Earth puts 2 first and isolation puts 1 first, so those two lead.
        ranked = [c['q'] for c in visibility.interleaved(self.cities, lambda c: c['population'])]
        self.assertEqual(set(ranked[:2]), {1, 2})
        self.assertEqual(sorted(ranked), [1, 2, 3, 4])
        # Cities 1 and 3 are 111 km from 2, which Natural Earth shows first.
        ranked = [c['q'] for c in visibility.dominated_last(self.cities, lambda c: c['population'])]
        self.assertEqual(ranked, [2, 4, 1, 3])

    def test_every_order_keeps_every_city(self):
        for name, rank in visibility.ORDERS.items():
            with self.subTest(name):
                ranked = rank(self.cities, lambda c: c['population'])
                self.assertEqual(sorted(c['q'] for c in ranked), [1, 2, 3, 4])

    def test_orders(self):
        self.assertEqual(order('population (today)', self.cities), [1, 2, 3, 4])
        self.assertEqual(order('isolation', self.cities), [1, 4, 2, 3])
        self.assertEqual(order('spaced population', self.cities), [1, 4, 3, 2])
        self.assertEqual(order('Natural Earth zoom', self.cities), [2, 1, 4, 3])

    def test_capitals_gain_a_place_only_where_it_decides(self):
        rivals = [city(1, 0, 0, 100), city(2, 90, 0, 60), city(3, -90, 0, 40, capital=True)]
        self.assertEqual(order('spaced population', rivals), [1, 2, 3])
        self.assertEqual(order('spaced, capitals doubled', rivals), [1, 3, 2])

    def test_every_policy_keeps_every_city_and_ignores_input_order(self):
        tied = self.cities + [city(5, 0, 50, 30), city(6, 0, -50, 30)]
        for name in policies.POLICIES:
            self.assertEqual(sorted(order(name, tied)), [1, 2, 3, 4, 5, 6])
            self.assertEqual(order(name, tied), order(name, tied[::-1]), name)


class NaturalEarthRank(unittest.TestCase):
    def place(self, q, lon, lat, zoom, name='Town'):
        return {'q': q, 'v': audit.vector(lon, lat), 'zoom': zoom, 'name': name, 'name_en': name}

    def rank(self, *places):
        shipped = {**city(1, 0, 0, 5000000), 'name': 'Alpha', 'tier': 0}
        return natural_earth.rank([shipped], places)[0]

    def test_steps(self):
        self.assertEqual([natural_earth.size_class(z) for z in (1.7, 2.7, 3, 3.7, 4, 4.7, 9)],
                         [0, 0, 1, 1, 2, 3, 3])

    def test_an_item_far_away_is_not_the_city(self):
        self.assertEqual(self.rank(self.place(1, .1, 0, 3))['class'], 1)
        # One degree is 111 km: the same item on another town, as with Pyongyang and Pyongsan.
        self.assertEqual(self.rank(self.place(1, .1, 0, 4), self.place(1, 1, 0, 1.7))['class'], 2)
        self.assertEqual(self.rank(self.place(1, 1, 0, 1.7))['match'], 'none')

    def test_a_name_counts_only_nearby_and_only_once(self):
        self.assertEqual(self.rank(self.place(9, .1, 0, 2, 'Alpha'))['class'], 0)
        self.assertEqual(self.rank(self.place(9, 1, 0, 2, 'Alpha'))['class'], 3)
        both = self.rank(self.place(8, .1, 0, 2, 'Alpha'), self.place(9, 0, .1, 2, 'Alpha'))
        self.assertEqual((both['class'], both['match']), (3, 'more than one'))

    def test_a_large_population_does_not_raise_an_unmatched_city(self):
        self.assertEqual(self.rank(self.place(9, .1, 0, 1.7))['class'], natural_earth.LAST_CLASS)


if __name__ == '__main__':
    unittest.main()
