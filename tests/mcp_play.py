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
        self.assertEqual(len(names), 10)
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


if __name__ == "__main__":
    unittest.main()
