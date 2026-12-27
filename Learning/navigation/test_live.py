"""Offline fixtures and a loopback smoke test. No game dependency."""
import http.client
import json
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import patch

if __package__:
    from . import live
else:
    import live


HEADER = ("sec,count,slot,life,team,x,y,z,yaw,hp,tx,ty,tz,wx,wy,wz,hit,hx,hy,hz,"
          "frame,sx,sz,q1x,q1y,q1z,flag,owner,fx,fy,fz,hold,cover,give,place,end\n")


def row(sec=0, slot=0, hit=1, end=1):
    return (f"{sec},2,{slot},1,1,1,2,3,.1,100,4,5,6,7,8,9,{hit},3,3.15,3,"
            f"{int(sec*60)},9,3,8,8,9,0,1,4,5,6,0,1,0,1,{end}\n")


class StreamTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.csv = self.root / "trace.csv"
        self.stream = live.Stream(self.csv, "XP0_Metro")

    def write(self, text):
        self.csv.write_bytes(text.encode())

    def test_incomplete_write_and_resume(self):
        self.assertFalse(self.stream.read()["frames"])
        self.write(HEADER + row(end=0) + row(slot=1)[:8])
        page = self.stream.read()
        self.assertEqual(page["cursor"], len(HEADER))
        self.assertFalse(page["frames"])
        with self.csv.open("ab") as f:
            f.write(row(slot=1)[8:].encode())
        page = self.stream.read(page["cursor"])
        self.assertEqual(len(page["frames"][0]["bots"]), 2)
        self.assertEqual(page["cursor"], self.csv.stat().st_size)
        self.assertEqual(self.stream.read(page["cursor"])["frames"], [])
        with self.csv.open("ab") as f:
            f.write(row(.25).encode())
        update = self.stream.read(page["cursor"])
        self.assertFalse(update["reset"])
        self.assertEqual(update["frames"][0]["sec"], .25)

    def test_phases_in_live_and_legacy_rows(self):
        self.write(HEADER+row())
        self.assertNotIn('phases',self.stream.read()['frames'][0]['bots'][0])
        self.write(HEADER.replace('end','rawx,decision,lipvault,end')+row()[:-2]+'9,8,1,1\n')
        phases=self.stream.read()['frames'][0]['bots'][0]['phases']
        self.assertEqual((phases[0],phases[15],phases[18]),(9,8,1))
        self.assertIsNone(phases[1])

    def test_shrink_and_map_change(self):
        self.write(HEADER + row() + row(.25))
        old = self.stream.read()
        self.assertEqual(old["map"], "XP0_Metro")
        self.write(HEADER + row())
        self.csv.with_suffix(".map").write_bytes(b"MP_Prison_ConquestLarge0")
        page = self.stream.read(old["cursor"])
        self.assertTrue(page["reset"])
        self.assertEqual(page["map"], "MP_Prison")
        self.csv.unlink()
        self.assertTrue(self.stream.read(page["cursor"])["reset"])

    def test_real_hits_are_separate_from_unknown(self):
        self.write(HEADER + row() + row(.25, hit=0) + row(.5, hit="nan"))
        page = self.stream.read()
        a, b, c = (f["bots"][0] for f in page["frames"])
        self.assertEqual(a["hit"], [3, 3.15, 3])
        self.assertEqual(a["clear"], 0)
        self.assertEqual(a["route"], [[8, 8, 9]])
        self.assertEqual(a["place"], 1)
        self.assertEqual(page["frames"][0]["flags"][0]["x"], 4)
        self.assertEqual(b["ray"], [[1, 3.15, 3], [5, 3.15, 3]])
        self.assertIsNone(b["hit"])
        self.assertEqual(b["clear"], 1)
        self.assertIsNone(c["clear"])
        self.assertIsNone(c["ray"])
        json.dumps(page, allow_nan=False)

    def test_legacy_and_paging(self):
        self.write(",".join(live.CORE) + ",wY\n" +
                   "".join(f"{sec},2,{slot},1,2,10,11,12,0,100,13\n" for sec in range(12) for slot in (0, 1)))
        with patch.object(live, "PAGE", 100):
            frames = []
            cursor = 0
            while True:
                page = self.stream.read(cursor)
                frames.extend(page["frames"])
                self.assertGreater(page["cursor"], cursor)
                cursor = page["cursor"]
                if not page["more"]:
                    break
        self.assertEqual([f["sec"] for f in frames], list(range(12)))
        self.assertTrue(all(len(f["bots"]) == 2 for f in frames))
        self.assertIsNone(frames[0]["bots"][1]["wy"])
        with patch.object(live, "TAIL", 175), patch.object(live, "PAGE", 200):
            last = self.stream.read(tail=True)
            self.assertTrue(last["frames"] and len(last["frames"]) < 5)
            self.assertEqual(last["frames"][-1]["sec"], 11)
            self.assertFalse(last["more"])
            self.assertTrue(all(len(f["bots"]) == 2 for f in last["frames"]))

    def test_loopback(self):
        self.write(HEADER + row())
        site = self.root / "site"
        site.mkdir()
        (site / "index.html").write_bytes(b"viewer")
        (site / "nested.html").write_bytes(b"other")
        (self.root / "outside.html").write_bytes(b"outside")
        with live.server(site, self.csv, port=0) as httpd:
            thread = threading.Thread(target=httpd.serve_forever, daemon=True)
            thread.start()
            try:
                def get(path):
                    conn = http.client.HTTPConnection(*httpd.server_address, timeout=2)
                    try:
                        conn.request("GET", path)
                        response = conn.getresponse()
                        return response.status, response.read()
                    finally:
                        conn.close()
                self.assertEqual(httpd.server_address[0], "127.0.0.1")
                self.assertEqual(get("/"), (200, b"viewer"))
                self.assertEqual(get("/%2E%2E/outside.html")[0], 404)
                self.assertEqual(get("/api/live?after=-1")[0], 400)
                status, payload = get("/api/live?after=0")
                self.assertEqual(status, 200)
                self.assertEqual(len(json.loads(payload)["frames"]), 1)
            finally:
                httpd.shutdown()
                thread.join(timeout=2)


if __name__ == "__main__":
    unittest.main()
