"""Run with python3 -B test_generate.py. No compiler or dependencies needed."""
import unittest
from pathlib import Path

from generate import generate


class GenerateTests(unittest.TestCase):
    def test_checked_subset(self):
        fixture = Path(__file__).resolve().parents[2] / "tests/fixtures/bound_fixture.cf"
        code = generate(fixture.read_text(), ["zero", "two", "fp2"])
        self.assertIn("pub fn zero(&self)", code)
        self.assertIn("pub fn two(&self, a0: i64, a1: i64)", code)
        self.assertIn("pub fn fp2_batch(&self, rows: &[[f64; 2]]", code)
        self.assertIn("with_f64::<2, _>(Some(self.module)", code)
        self.assertIn("f.invoke()", code)
        self.assertIn("f.invoke(a0, a1)", code)
        self.assertNotIn("fp_mixed", code)

    def test_multiline_and_comments(self):
        code = generate('''# c def skip() -> int:
let text = "c def skip() -> int:"
c def entry(
    x: int, # another comment
    y: i64,
) -> int:
    return x + y
''', [])
        self.assertIn("with_i64::<2, _>", code)
        self.assertNotIn("skip", code)

    def test_reject_incompatible_types(self):
        for declaration in [
            "c def a(x: int, y: f64) -> int:",
            "c def b(x: &int) -> int:",
            "c def c(x: object) -> int:",
            "c def d() -> SomeStruct:",
            "c def e(a: f64, b: f64, c: f64, d: f64, e: f64) -> f64:",
            "c def f(a: f32) -> f64:",
            "c def g(x: int):",
            "c def impl() -> int:",
            "c def from_module() -> int:",
        ]:
            with self.subTest(declaration=declaration), self.assertRaises(ValueError):
                generate(declaration, [])

    def test_missing_or_conflicting_names(self):
        source = "c def work() -> int:\nc def work_batch() -> int:\n"
        for selected in [[], ["unknown"]]:
            with self.assertRaises(ValueError):
                generate(source, selected)


if __name__ == "__main__":
    unittest.main()
