# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
"""scripts/pick_ios_simulator.py picks the device of CI's iPadOS simulator probe."""

import importlib.util
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
_spec = importlib.util.spec_from_file_location("pick_ios_simulator", REPO / "scripts" / "pick_ios_simulator.py")
pick_ios_simulator = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(pick_ios_simulator)

IOS_18 = "com.apple.CoreSimulator.SimRuntime.iOS-18-6"
IOS_26 = "com.apple.CoreSimulator.SimRuntime.iOS-26-5"
WATCH = "com.apple.CoreSimulator.SimRuntime.watchOS-11-5"


def device(udid, name, state="Shutdown", available=True):
    return {"udid": udid, "name": name, "state": state, "isAvailable": available}


class PickTest(unittest.TestCase):
    def test_an_ipad_of_the_newest_runtime(self):
        devices = {IOS_18: [device("a", "iPad Air"), device("b", "iPhone 16")],
                   IOS_26: [device("c", "iPad Pro 13-inch"), device("d", "iPhone 17")]}
        self.assertEqual(pick_ios_simulator.pick(devices), "c")

    def test_an_ipad_before_a_newer_iphone(self):
        devices = {IOS_18: [device("a", "iPad Air")], IOS_26: [device("d", "iPhone 17")]}
        self.assertEqual(pick_ios_simulator.pick(devices), "a")

    def test_a_booted_ipad_first(self):
        devices = {IOS_26: [device("c", "iPad Pro"), device("e", "iPad mini", state="Booted")]}
        self.assertEqual(pick_ios_simulator.pick(devices), "e")

    def test_an_iphone_when_no_ipad(self):
        devices = {IOS_26: [device("d", "iPhone 17")], WATCH: [device("w", "Apple Watch")]}
        self.assertEqual(pick_ios_simulator.pick(devices), "d")

    def test_none_without_an_available_ios_device(self):
        devices = {IOS_26: [device("c", "iPad Pro", available=False)], WATCH: [device("w", "iPad-like watch")]}
        self.assertIsNone(pick_ios_simulator.pick(devices))


if __name__ == "__main__":
    unittest.main()
