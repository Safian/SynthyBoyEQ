#!/usr/bin/env python3
"""Regression checks for the pinned simulator's narrow chunk-reset exception."""
import runpy
import unittest
from pathlib import Path

check = runpy.run_path(str(Path(__file__).with_name("test-mpc-host-sim.py")))
verify = check["only_expected_resets"]
report = """== Check 3: state round-trip (effGetChunk -> randomise -> effSetChunk) ==
FAIL  param 0 "Undo": saved 1.00000 but after effSetChunk it is 0.00000 ("Off")
FAIL  state round-trip: 1 parameter(s) did not come back from the saved chunk
== Check 5: output sanity (all passes) ==
PASS  no NaN/Inf anywhere in the main pass
Result: FAIL  (18 passed, 1 warnings, 2 failures)
"""


class SimulatorContract(unittest.TestCase):
    def test_only_intended_action_reset_is_qualified(self):
        self.assertTrue(verify(report, ["act_undo"]))
        self.assertFalse(verify(report, ["band_gain"]))
        self.assertFalse(verify(report, []))

    def test_wrong_value_count_section_or_other_failure_is_rejected(self):
        for changed in (
            report.replace("0.00000", "0.50000"),
            report.replace("1 parameter(s)", "2 parameter(s)"),
            report.replace("Check 3:", "Check 2:"),
            report.replace("PASS  no NaN", "FAIL  NaN"),
            report.replace("2 failures", "3 failures"),
            report.split("Result:")[0],
        ):
            with self.subTest(changed=changed):
                self.assertFalse(verify(changed, ["act_undo"]))


if __name__ == "__main__":
    unittest.main()
