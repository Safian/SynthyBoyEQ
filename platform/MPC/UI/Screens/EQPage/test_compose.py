import unittest
from compose import compose, contracts

from layout_test_support import fragment, sample_fragments, assert_layout

class EQPageTests(unittest.TestCase):
    def setUp(self):
        self.fragments = sample_fragments()

    def test_contract_ownership(self):
        self.assertIn(("ParametricEQ","frequencyHz"), contracts())

    def test_layout(self):
        result = compose(self.fragments)
        self.assertEqual(len(result["controls"]),10)
        assert_layout(self,result)

    def test_oversized_fragment(self):
        self.fragments["dial"]=fragment(900,136)
        with self.assertRaises(ValueError):
            compose(self.fragments)

if __name__ == "__main__":
    unittest.main()
