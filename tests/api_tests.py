"""Integration tests: HTTP -> adapter -> actual C++ Hotel -> persistent file.

Uses only Python's standard library. All records live in a temporary directory.
"""
import json
import socket
import subprocess
import tempfile
import time
import unittest
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class HotelHTTPTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix="hotel-api-")
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            cls.port = sock.getsockname()[1]
        cls.base = f"http://127.0.0.1:{cls.port}"
        cls.data = str(Path(cls.temp.name) / "state.bin")
        cls.start()

    @classmethod
    def start(cls):
        cls.process = subprocess.Popen(
            [str(ROOT / "build/hotel_web"), "--port", str(cls.port),
             "--data", cls.data, "--web-root", str(ROOT / "web")],
            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
        )
        for _ in range(100):
            if cls.process.poll() is not None:
                raise RuntimeError(cls.process.stderr.read().decode())
            try:
                with urllib.request.urlopen(cls.base + "/api/health", timeout=1) as res:
                    if res.status == 200:
                        return
            except (OSError, urllib.error.URLError):
                time.sleep(0.05)
        raise RuntimeError("C++ server did not become ready")

    @classmethod
    def stop(cls):
        cls.process.terminate()
        cls.process.wait(timeout=8)
        cls.process.stderr.close()

    @classmethod
    def tearDownClass(cls):
        cls.stop()
        cls.temp.cleanup()

    def request(self, path, data=None, expected=200, headers=None, raw=None, method=None):
        body = (urllib.parse.urlencode(data).encode() if data is not None else raw)
        req = urllib.request.Request(self.base + path, data=body, method=method)
        if body is not None:
            req.add_header("Content-Type", "application/x-www-form-urlencoded")
        for key, value in (headers or {}).items():
            req.add_header(key, value)
        try:
            response = urllib.request.urlopen(req, timeout=8)
        except urllib.error.HTTPError as error:
            response = error
        with response:
            content = response.read().decode()
            self.assertEqual(response.status, expected, content)
            if "application/json" in response.headers.get("Content-Type", ""):
                return json.loads(content)
            return content

    def state(self, **params):
        query = {"checkIn": "2030-06-10", "checkOut": "2030-06-12", **params}
        return self.request("/api/state?" + urllib.parse.urlencode(query))

    def test_structures_snapshot(self):
        before = self.state()
        demo = self.request("/api/structures?demo=1")
        self.assertTrue(demo["demo"])
        self.assertEqual(len(demo["rooms"]), 18)
        history = {b["id"]: b for b in demo["history"]}
        for tree in demo["trees"]:
            nodes = {n["id"]: n for n in tree["nodes"]}
            self.assertEqual(bool(tree["root"]), bool(nodes))
            visited = set()
            def visit(id, low=None, high=None):
                if not id:
                    return -1
                self.assertNotIn(id, visited)
                visited.add(id)
                n = nodes[id]
                key = (n["start"], id)
                if low is not None:
                    self.assertGreater(key, low)
                if high is not None:
                    self.assertLess(key, high)
                self.assertTrue(history[id]["active"])
                self.assertEqual(history[id]["roomId"], tree["roomId"])
                maximum = max(n["end"], visit(n["left"], low, key), visit(n["right"], key, high))
                self.assertEqual(n["maxOut"], maximum)
                return maximum
            visit(tree["root"])
            self.assertEqual(visited, set(nodes))
        for key in ["vip", "services"]:
            heap = demo[key]
            self.assertEqual(len(heap), 5)
            rank = lambda n: (n["priority"], -n["sequence"])
            for i in range(1, len(heap)):
                self.assertGreaterEqual(rank(heap[(i - 1) // 2]), rank(heap[i]))
        self.assertEqual([w["id"] for w in demo["queue"]], [1, 2])
        self.assertGreater(demo["stack"][0]["id"], demo["stack"][1]["id"])
        self.assertTrue(all(not b["active"] for b in demo["stack"]))
        self.assertEqual(demo["stack"][0]["next"], demo["stack"][1]["id"])
        self.assertEqual(demo["stack"][-1]["next"], 0)
        self.assertEqual(demo["queue"][0]["next"], demo["queue"][1]["id"])
        self.assertEqual(demo["queue"][-1]["next"], 0)
        for i, b in enumerate(demo["history"]):
            self.assertEqual(b["next"], demo["history"][i+1]["id"] if i+1<len(demo["history"]) else 0)
        self.assertEqual(self.state(), before, "Demo and inspection must not mutate hotel data")
        live = self.request("/api/structures?demo=0")
        self.assertFalse(live["demo"])
        self.assertEqual(len(live["history"]), len(before["bookings"]))
        self.assertEqual(live["stack"][0]["id"] if live["stack"] else 0, before["undoBookingId"])
        self.request("/api/structures?demo=bad", expected=400)
        self.assertTrue(self.request("/structures.js"))
        self.assertTrue(self.request("/structures.css"))

    def test_end_to_end(self):
        page = self.request("/")
        self.assertIn("<!doctype html", page.lower())
        self.assertTrue(self.request("/app.js"))
        self.assertTrue(self.request("/styles.css"))
        self.assertIn("<!doctype html", self.request("/", headers={"Sec-Fetch-Site": "cross-site"}).lower())
        initial = self.state()
        self.assertEqual(len(initial["rooms"]), 18)
        self.assertEqual(initial["stats"]["availableRooms"], 18)
        guest = 'Nguyễn An <script>alert("x")</script>'
        booking = {"roomId": 101, "guest": guest, "phone": "0901234567",
                   "checkIn": "2030-06-10", "checkOut": "2030-06-12"}
        created = self.request("/api/book", booking)
        self.assertTrue(created["ok"])
        self.request("/api/book", booking, expected=400)
        self.assertEqual(self.state()["bookings"][0]["guest"], guest)
        self.assertEqual(self.state()["stats"]["availableRooms"], 17)
        self.assertEqual(self.state(checkIn="2030-06-12", checkOut="2030-06-13")["stats"]["availableRooms"], 18)
        self.request("/api/cancel", {"bookingId": created["id"]})
        self.assertEqual(self.state()["undoBookingId"], created["id"])
        self.request("/api/undo", {})
        self.assertTrue(next(b for b in self.state()["bookings"] if b["id"] == created["id"])["active"])

        standards = [r for r in self.state()["rooms"] if r["type"] == 1]
        for room in standards:
            if room["id"] != 101:
                self.request("/api/book", {**booking, "roomId": room["id"], "guest": f"Guest {room['id']}"})
        waiting = {"guest": "Khách thường", "phone": "0911111111", "checkIn": "2030-06-10",
                   "checkOut": "2030-06-12", "type": 1, "maxPrice": 1000000000, "priority": 0}
        regular = self.request("/api/wait", waiting)
        vip = self.request("/api/wait", {**waiting, "guest": "Khách VIP", "phone": "0922222222", "priority": 5})
        self.assertEqual([w["id"] for w in self.state()["waitlist"]], [vip["id"], regular["id"]])
        self.request("/api/cancel", {"bookingId": created["id"]})
        self.request("/api/wait/process", {})
        after = self.state()
        self.assertTrue(any(b["guest"] == "Khách VIP" and b["active"] for b in after["bookings"]))
        self.assertEqual([w["id"] for w in after["waitlist"]], [regular["id"]])
        self.request("/api/undo", {}, expected=400)
        self.assertEqual(self.state()["undoBookingId"], created["id"])
        self.request("/api/wait/remove", {"id": regular["id"]})

        normal = self.request("/api/service", {"roomId": 101, "kind": "cleaning", "note": "Dọn buổi sáng", "urgency": 1})
        urgent = self.request("/api/service", {"roomId": 101, "kind": "food", "note": "Dị ứng đậu phộng", "urgency": 5})
        self.assertEqual([s["id"] for s in self.state()["services"]], [urgent["id"], normal["id"]])
        self.request("/api/service/process", {})
        self.assertEqual([s["id"] for s in self.state()["services"]], [normal["id"]])

        filtered = self.state(type=2, sort="desc")
        room_by_id = {r["id"]: r for r in filtered["rooms"]}
        ordered = [room_by_id[id] for id in filtered["roomOrder"]]
        self.assertTrue(all(r["type"] == 2 for r in ordered))
        self.assertEqual([r["price"] for r in ordered], sorted([r["price"] for r in ordered], reverse=True))

        before_restart = self.state()
        self.stop()
        self.start()
        self.assertEqual(self.state(), before_restart, "All data and undo must survive restart")

        for bad in ["2030-02-29", "2030-13-01", "2030-06-10oops", "1999-12-31"]:
            self.request("/api/book", {**booking, "checkIn": bad}, expected=400)
        self.request("/api/book", {**booking, "checkOut": "2030-06-10"}, expected=400)
        self.request("/api/book", {**booking, "guest": "A" * 81}, expected=400)
        self.request("/api/service", {"roomId": 999, "kind": "food", "note": "", "urgency": 1}, expected=400)
        self.request("/api/book", raw=b"roomId=101&roomId=102", expected=400)
        self.request("/api/book", raw=b"guest=%00", expected=400)
        self.request("/api/book", raw=b"roomId=102&guest=%FF&phone=0901234567&checkIn=2030-06-10&checkOut=2030-06-12", expected=400)
        self.request("/api/undo", {}, headers={"Origin": "https://example.com"}, expected=403)
        self.request("/api/undo", {}, headers={"Sec-Fetch-Site": "cross-site"}, expected=403)
        self.request("/api/undo", {}, headers={"Host": "example.com"}, expected=403)
        self.request("/../main.cpp", expected=404)
        self.request("/api/unknown", {}, expected=404)
        self.request("/api/state", method="DELETE", expected=405)
        self.assertEqual(self.state(), before_restart, "Rejected requests must not change state")
        print("\nHTTP workflow, persistence, input validation and origin checks passed.")


if __name__ == "__main__":
    unittest.main(verbosity=2)
