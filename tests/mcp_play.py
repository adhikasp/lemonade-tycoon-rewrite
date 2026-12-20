"""Integration-test stdio MCP against a separate, live game with disposable saves."""
import json
import os
from pathlib import Path
import selectors
import socket
import stat
import subprocess
import sys
import tempfile
import time
import unittest

GAME, ASSETS = map(str, map(Path, sys.argv[1:3]))
sys.argv = [sys.argv[0]]


class LiveGame(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="lt-mcp-")
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.sock = self.root / "game.sock"
        self.saves = self.root / "saves"
        self.env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                        LT_ASSETS=ASSETS, LT_DATA_DIR=str(self.saves))
        self.log = (self.root / "game.log").open("w+")
        self.addCleanup(self.log.close)
        self.start_game()
        self.bridge = subprocess.Popen(
            [GAME, "--mcp-stdio", "--mcp-socket", str(self.sock)], stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, stderr=self.log, text=True, env=self.env,
        )
        self.addCleanup(self.stop, self.bridge)
        self.seq = 0

    @staticmethod
    def stop(process):
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=3)
        for stream in (process.stdin, process.stdout):
            if stream:
                stream.close()

    def start_game(self):
        self.game = subprocess.Popen([GAME, "--mcp-socket", str(self.sock)],
                                     env=self.env, stdout=self.log, stderr=self.log)
        self.addCleanup(self.stop, self.game)
        for _ in range(160):
            if self.sock.is_socket():
                with socket.socket(socket.AF_UNIX) as probe:
                    try:
                        probe.connect(str(self.sock))
                        return
                    except ConnectionRefusedError:
                        pass
            if self.game.poll() is not None:
                break
            time.sleep(.025)
        self.log.seek(0)
        self.fail("Live game did not publish its socket: " + self.log.read())

    def rpc(self, method, params=None, notification=False):
        self.seq += 1
        request = {"jsonrpc": "2.0", "method": method}
        if not notification:
            request["id"] = self.seq
        if params is not None:
            request["params"] = params
        self.bridge.stdin.write(json.dumps(request) + "\n")
        self.bridge.stdin.flush()
        if notification:
            return
        with selectors.DefaultSelector() as ready:
            ready.register(self.bridge.stdout, selectors.EVENT_READ)
            self.assertTrue(ready.select(5), "stdio server timed out")
            line = self.bridge.stdout.readline()
        reply = json.loads(line)
        self.assertEqual(reply["id"], self.seq)
        return reply

    def tool(self, tool_name, *, error=False, **args):
        reply = self.rpc("tools/call", {"name": tool_name, "arguments": args})["result"]
        self.assertEqual(reply["isError"], error, reply)
        return reply["content"][0]["text"] if error else reply["structuredContent"]

    def test_protocol_and_stand(self):
        self.assertEqual(stat.S_IMODE(self.sock.stat().st_mode), 0o600)
        self.assertEqual(self.rpc("initialize", {"protocolVersion": "2025-06-18",
                         "capabilities": {}, "clientInfo": {"name":"fixture","version":"1"}})
                         ["result"]["protocolVersion"], "2025-06-18")
        self.rpc("notifications/initialized", notification=True)
        names = {t["name"] for t in self.rpc("tools/list")["result"]["tools"]}
        classic = {n for n in names if not n.startswith("festival_")}
        self.assertEqual(len(classic), 10)  # Classic tool set is unchanged
        self.assertEqual(len(names) - len(classic), 11)  # Festival Week tools are namespaced
        self.assertEqual(self.rpc("missing")["error"]["code"], -32601)
        self.assertEqual(self.rpc("tools/call", {"name":"missing"})["error"]["code"], -32602)
        # An incomplete request cannot block a second connection or the SDL loop.
        with socket.socket(socket.AF_UNIX) as stalled:
            stalled.connect(str(self.sock))
            stalled.sendall(b"{")
            self.assertEqual(self.tool("get_state")["phase"], "title")
        self.assertEqual(self.tool("new_career", name="MCP Fixture", seed=20261218)["cash"], 50)
        self.assertIn("kind", self.tool("buy_supplies", kind=9, pack=2, error=True))
        self.assertIn("unknown", self.tool("get_state", injected=1, error=True).lower())
        self.assertIn("expected_day", self.tool("sell_day", expected_day=0, error=True))
        self.assertEqual(self.tool("get_state")["cash"], 50)
        original = self.tool("get_state")
        self.tool("manage_stand", location=9, upgrade=0, error=True)
        self.assertEqual(self.tool("get_state"), original, "rejected stand change wasn't atomic")
        self.tool("buy_supplies", kind=2, pack=1)
        self.tool("set_recipe", lemons=4, sugar=2, ice=2, price_cents=100)
        results = self.tool("sell_day", expected_day=1)
        self.assertEqual(results["phase"], "results")
        self.assertGreater(results["recent_days"][-1]["sold"], 0)
        self.assertGreater(results["cash"], 50)
        self.tool("sell_day", expected_day=1, error=True)
        self.tool("next_morning", expected_day=1)
        self.tool("next_morning", expected_day=1, error=True)
        saved = self.tool("save_stand")
        self.assertEqual(saved["day"], 2)
        self.assertIn("day 2 cash", (self.saves / "slot1.sav").read_text())
        self.assertFalse((self.saves / "slot2.sav").exists())

        # A second game cannot replace another game's endpoint.
        other = subprocess.run([GAME,"--mcp-socket",str(self.sock)], env=self.env,
                               capture_output=True, text=True, timeout=5)
        self.assertNotEqual(other.returncode, 0)
        self.assertEqual(self.tool("get_state")["company"], "MCP Fixture")
        # After a process exit, the next game can reclaim the stale socket and load the save.
        self.game.kill()
        self.game.wait(timeout=3)
        self.assertTrue(self.sock.is_socket(), "hard exit leaves a stale endpoint")
        self.start_game()
        restored = self.tool("load_career", slot=1)
        self.assertEqual(restored, saved)

    PLAN = dict(location=0, buy_lemons=10, buy_sugar=5, buy_ice=10, buy_cups=20,
                lemons=3, sugar=2, ice=3, price_cents=90)

    def test_festival_week(self):
        self.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                "clientInfo": {"name": "fixture", "version": "1"}})
        self.assertFalse(self.tool("festival_get_state")["active"])
        self.tool("festival_commit", expected_day=1, revision=0, error=True, **self.PLAN)
        st = self.tool("festival_new_week", seed=7)
        self.assertEqual((st["phase"], st["day"], st["cash_cents"]), ("planning", 1, 5000))
        self.assertTrue((self.saves / "festival-slot1.sav").exists())
        self.assertFalse((self.saves / "slot1.sav").exists(), "Classic slots must stay untouched")
        self.tool("festival_new_week", seed=8, error=True)  # a week is already running
        # Stale or missing guards are rejected without changing anything.
        self.tool("festival_commit", expected_day=2, revision=st["revision"], error=True, **self.PLAN)
        self.tool("festival_commit", expected_day=1, revision=st["revision"] + 5, error=True, **self.PLAN)
        self.tool("festival_commit", expected_day=1, error=True, **self.PLAN)
        self.assertEqual(self.tool("festival_get_state"), st)
        bad = dict(self.PLAN, price_cents=7)
        self.tool("festival_preview", expected_day=1, revision=st["revision"], error=True, **bad)
        pv = self.tool("festival_preview", expected_day=1, revision=st["revision"], **self.PLAN)
        self.assertEqual(self.tool("festival_get_state"), st, "preview must not mutate")
        self.assertIn("cost", pv)
        self.assertIn(pv["cost"]["limiting_input"], ("lemons", "sugar", "ice", "cups"))
        self.assertIn("quality_note", pv["cost"])
        # Declining a festival that is not on offer yet must be refused (it would forfeit the finale).
        early = dict(self.PLAN, festival="decline")
        self.tool("festival_preview", expected_day=1, revision=st["revision"], error=True, **early)
        nobuy = {k: v for k, v in self.PLAN.items() if not k.startswith("buy_")}
        self.tool("festival_preview", expected_day=1, revision=st["revision"], **nobuy)  # buy_* are optional
        over = dict(self.PLAN, buy_lemons=41)  # schema max is the real stock cap
        self.tool("festival_preview", expected_day=1, revision=st["revision"], error=True, **over)
        ready = self.tool("festival_commit", expected_day=1, revision=st["revision"], **self.PLAN)
        self.assertEqual(ready["phase"], "ready")
        self.assertLess(ready["cash_cents"], 5000)
        self.tool("festival_commit", expected_day=1, revision=st["revision"], error=True, **self.PLAN)
        undone = self.tool("festival_undo", expected_day=1, revision=ready["revision"])
        self.assertEqual((undone["phase"], undone["cash_cents"]), ("planning", 5000))
        ready = self.tool("festival_commit", expected_day=1, revision=undone["revision"], **self.PLAN)
        # The forecast is public; the realized day appears only after opening.
        self.assertEqual(ready["today"]["arrivals"], 0)
        self.assertTrue(all(b["arrivals"] == 0 for b in ready["today"]["blocks"]))
        self.assertNotIn("weather", ready["today"])
        self.assertNotIn("celsius", ready["today"])
        self.tool("festival_preview", expected_day=1, revision=ready["revision"], festival="maybe", error=True, **self.PLAN)
        opened = self.tool("festival_open", expected_day=1, revision=ready["revision"])
        self.assertEqual(opened["phase"], "open")
        stepped = self.tool("festival_step", expected_day=1, revision=opened["revision"])
        self.assertEqual(len(stepped["today"]["blocks"]), 1)
        self.tool("festival_save", error=True)  # not while the stand is open
        report = self.tool("festival_skip", expected_day=1, revision=stepped["revision"])
        self.assertEqual(report["phase"], "report")
        self.assertEqual(report["revision"], stepped["revision"] + 1, "skip is one revision")
        self.assertEqual(len(report["today"]["blocks"]), 3)
        day = report["today"]
        self.assertEqual(day["served"] + day["lost_price"] + day["lost_capacity"] + day["lost_stock"], day["arrivals"])
        self.tool("festival_week_result", error=True)  # still running
        self.tool("festival_save")
        nxt = self.tool("festival_next", expected_day=1, revision=report["revision"])
        self.assertEqual((nxt["phase"], nxt["day"]), ("planning", 2))
        self.tool("festival_next", expected_day=1, revision=report["revision"], error=True)
        self.assertEqual(self.tool("festival_get_state")["history"][0]["day"], 1)
        # Classic tools still work beside it and use their own slots.
        # While a Festival Week owns the screen Classic refuses to start a career.
        self.assertIn("title", self.tool("new_career", name="Classic", seed=1, error=True))
        self.assertFalse((self.saves / "slot1.sav").exists())

    def test_festival_full_week_is_reproducible(self):
        self.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                "clientInfo": {"name": "fixture", "version": "1"}})
        def play():
            st = self.tool("festival_new_week", seed=11)
            for _ in range(7):
                self.assertEqual(st["phase"], "planning")
                g = dict(expected_day=st["day"], revision=st["revision"])
                plan = dict(self.PLAN, buy_lemons=max(0, 10 - st["stock"]["lemons"]),
                            buy_sugar=max(0, 5 - st["stock"]["sugar"]), buy_ice=10,
                            buy_cups=max(0, 20 - st["stock"]["cups"]))
                st = self.tool("festival_commit", **g, **plan)
                st = self.tool("festival_open", expected_day=st["day"], revision=st["revision"])
                st = self.tool("festival_skip", expected_day=st["day"], revision=st["revision"])
                st = self.tool("festival_next", expected_day=st["day"], revision=st["revision"])
            self.assertEqual(st["phase"], "finished")
            return self.tool("festival_week_result")
        first = play()
        self.assertEqual(len(first["days"]), 7)
        self.assertIn(first["outcome"], ("cleared", "missed"))
        self.tool("festival_get_state")
        # A second week uses the next free slot but the same seed gives the same result.
        second = play()
        self.assertEqual(first["days"], second["days"])
        self.assertEqual(first["final_cash_cents"], second["final_cash_cents"])
        self.assertTrue((self.saves / "festival-slot2.sav").exists())
        # Slots must not run out: weeks 3, 4 and 5 (all three slots used) reuse the finished week's slot.
        for _ in range(3):
            again = play()
            self.assertEqual(first["final_cash_cents"], again["final_cash_cents"])
        self.assertFalse((self.saves / "festival-slot4.sav").exists())


if __name__ == "__main__":
    unittest.main()
