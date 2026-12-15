# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import sparkle_vendor  # noqa: E402


class SparklePlacementTest(unittest.TestCase):
    def setUp(self):
        root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.src = root / "source.zip"
        self.src.write_bytes(b"new archive")
        self.dst = root / "Vendor" / "destination.zip"

    def test_replace_failure_removes_staging_file(self):
        self.dst.parent.mkdir()
        self.dst.write_bytes(b"previous archive")
        error = PermissionError("replace failed")
        with mock.patch.object(sparkle_vendor.os, "replace", side_effect=error) as replace:
            with self.assertRaises(PermissionError) as raised:
                sparkle_vendor.place(self.src, self.dst)

        self.assertIs(raised.exception, error)
        replace.assert_called_once()
        self.assertEqual(self.dst.read_bytes(), b"previous archive")
        self.assertEqual(list(self.dst.parent.glob(".sparkle-*")), [])

    def test_copy_failure_removes_staging_file(self):
        self.src.unlink()
        with self.assertRaises(FileNotFoundError) as raised:
            sparkle_vendor.place(self.src, self.dst)

        self.assertEqual(raised.exception.filename, str(self.src))
        self.assertFalse(self.dst.exists())
        self.assertEqual(list(self.dst.parent.glob(".sparkle-*")), [])

    def test_place_creates_and_replaces_destination(self):
        sparkle_vendor.place(self.src, self.dst)
        self.assertEqual(self.dst.read_bytes(), b"new archive")
        self.src.write_bytes(b"updated archive")
        sparkle_vendor.place(self.src, self.dst)
        self.assertEqual(self.dst.read_bytes(), b"updated archive")
        self.assertEqual(self.src.read_bytes(), b"updated archive")
        self.assertEqual(list(self.dst.parent.glob(".sparkle-*")), [])
