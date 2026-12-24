"""Runs tests/packet_coverage.py: every action wrapper must be called by a scenario bot, and the coverage table in
docs/PACKETS.md must match the code. Also checks each opcode has its row in the packet reference of docs/PACKETS.md."""
import os
import re
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import packet_coverage  # noqa: E402


class PacketCoverage(unittest.TestCase):
    def test_every_wrapper_has_a_scenario(self):
        w = packet_coverage.wrappers()
        c = packet_coverage.callers(w)
        self.assertEqual([n for n in sorted(w) if not c[n]], [])

    def test_every_public_function_is_called(self):
        names = packet_coverage.public_functions()
        self.assertIn("bot_self", names)
        self.assertIn("bot_game_logon", names)
        self.assertEqual(packet_coverage.uncalled(names), [])

    def test_every_public_function_is_documented(self):
        docs = os.path.dirname(packet_coverage.DOC)
        text = "".join(packet_coverage.read(os.path.join(docs, f)) for f in ("API.md", "PACKETS.md"))
        missing = [n for n in packet_coverage.public_functions() if not re.search(r"`%s`" % n, text)]
        self.assertEqual(missing, [])

    def test_uncalled_is_reported(self):
        self.assertEqual(packet_coverage.uncalled(["bot_self", "bot_no_such_function"]), ["bot_no_such_function"])

    def test_doc_table_is_current(self):
        w = packet_coverage.wrappers()
        self.assertEqual(packet_coverage.doc_table(), packet_coverage.table(w, packet_coverage.callers(w)))

    def test_reference_row_per_opcode(self):
        notes = open(packet_coverage.DOC, encoding="utf-8").read().split(packet_coverage.TABLE_BEGIN)[0]
        rows = set(int(m, 16) for m in re.findall(r"^\| 0x([0-9A-F]{2}) \|", notes, re.M))
        missing = sorted(set(packet_coverage.wrappers().values()) - rows)
        self.assertEqual(["0x%02X" % op for op in missing], [])

    def test_opcode_parse(self):
        w = packet_coverage.wrappers()
        self.assertEqual(w["bot_move_to"], 0x03)
        self.assertEqual(w["bot_chat"], 0x15)
        self.assertEqual(w["bot_walk_to_unit"], 0x02)
        self.assertEqual(w["bot_game_logon"], 0x68)


if __name__ == "__main__":
    unittest.main()
