"""Numerical checks for the light cutoffs in mesh_body.glsl."""
import math
from pathlib import Path
import random
import unittest

source = (Path(__file__).resolve().parents[1] / "shaders/mesh_body.glsl").read_text()


class NightLights(unittest.TestCase):
    def test_cone(self):
        self.assertIn("forwardDot * forwardDot > 0.81 * a2 * f2", source)
        rng = random.Random(55182)
        for _ in range(20000):
            a = [rng.uniform(-40, 40) for _ in range(3)]
            f = [rng.uniform(-3, 3) for _ in range(3)]
            dot = sum(x*y for x, y in zip(a, f))
            size = math.hypot(*a) * math.hypot(*f)
            passes = dot > 0 and dot*dot > 0.81 * size*size
            self.assertEqual(passes, dot / size > 0.9)

    def test_first_lamp(self):
        self.assertIn("if (kk < 0.0) continue;", source)
        for center in range(12):
            lamps = [center+j for j in (-1, 0, 1) if center+j >= 0]
            self.assertEqual(len(lamps), len(set(lamps)))
            self.assertEqual(lamps.count(0), int(center < 2))

    def test_highlights(self):
        self.assertIn("if (nh < 0.95) continue;", source)
        self.assertLess(0.95**250, 0.000003)
        for scale in (1.35, 0.85):
            self.assertIn(f"{scale} * glare", source)
            values = [x / (1 + scale*x) for x in (0, .01, .1, 1, 10, 100)]
            self.assertGreater(values[1], .0098)
            self.assertLess(values[-1], 1/scale)
            self.assertEqual(sorted(values), values)


if __name__ == "__main__":
    unittest.main()
