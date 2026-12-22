import unittest
from compose_tabs import compose_tabs, TABS

from layout_test_support import sample_fragments, assert_layout

class TabTests(unittest.TestCase):
    def test_all_tabs(self):
        fragments=sample_fragments()
        result=compose_tabs(fragments)
        self.assertEqual(result["tabs"],list(TABS))
        self.assertEqual(set(result["pages"]),set(TABS))
        for page in result["pages"].values():
            assert_layout(self,page)

if __name__=="__main__":
    unittest.main()
