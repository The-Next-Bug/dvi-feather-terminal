#!/usr/bin/env python3
"""docs/guide/gen/pages_site.py: the guide's versions as the Pages site, out of
release ZIPs made up here."""

import json
import os
import sys
import tempfile
import unittest
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "guide", "gen"))
import pages_site as s  # noqa: E402


class Site(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.releases = os.path.join(self.tmp.name, "releases")
        self.out = os.path.join(self.tmp.name, "site")
        os.makedirs(self.releases)

    def release(self, tag, *pages, name="dvi-guide-{}"):
        name = name.format(tag)
        os.makedirs(os.path.join(self.releases, tag))
        with zipfile.ZipFile(os.path.join(self.releases, tag, name + ".zip"), "w") as z:
            for page in pages:
                z.writestr(f"{name}/{page}", f"{tag} {page}")

    def dev(self, *pages):
        path = os.path.join(self.tmp.name, "dev")
        os.makedirs(path)
        for page in pages:
            with open(os.path.join(path, page), "w") as f:
                f.write("dev " + page)
        with open(os.path.join(path, "version.txt"), "w") as f:
            f.write("v0.22.0-3-gabc\n")
        return path

    def read(self, path):
        with open(os.path.join(self.out, path)) as f:
            return f.read()

    def test_versions(self):
        self.release("v0.22.0", "index.html", "a/old.html", "a/kept.html", "404.html",
                     name="dvi-terminal-{}-guide")  # its name up to v0.25.0
        self.release("v0.100.0", "index.html", "a/kept.html", "a/new.html", "api/index.html")
        self.release("v0.23.0", "index.html")
        self.release("v0.101.0-rc1", "index.html")  # a pre-release: not there
        s.build(self.out, self.releases, self.dev("index.html"))
        self.assertEqual(self.read("latest/a/new.html"), "v0.100.0 a/new.html")
        self.assertEqual(self.read("v0.22.0/a/old.html"), "v0.22.0 a/old.html")
        self.assertEqual(self.read("latest-dev/index.html"), "dev index.html")
        self.assertFalse(os.path.exists(os.path.join(self.out, "v0.101.0-rc1")))
        versions = json.loads(self.read("versions.json"))
        self.assertEqual(versions["latest"], "v0.100.0")
        self.assertEqual([v["path"] for v in versions["versions"]],
                         ["latest", "latest-dev", "v0.100.0", "v0.23.0", "v0.22.0"])
        self.assertEqual(versions["versions"][1]["name"], "latest-dev (v0.22.0-3-gabc)")
        # The old links: on to latest.
        self.assertIn('url=/dvi-feather-terminal/latest/"', self.read("index.html"))
        self.assertIn('url=/dvi-feather-terminal/latest/a/kept.html"', self.read("a/kept.html"))
        self.assertFalse(os.path.exists(os.path.join(self.out, "a", "old.html")))
        self.assertFalse(os.path.exists(os.path.join(self.out, "api")))
        self.assertIn("No such page", self.read("404.html"))

    def test_no_dev(self):
        self.release("v0.22.0", "index.html")
        s.build(self.out, self.releases)
        self.assertEqual(self.read("latest-dev/index.html"), "v0.22.0 index.html")

    def test_nothing(self):
        with self.assertRaises(SystemExit):
            s.build(self.out, self.releases)


if __name__ == "__main__":
    unittest.main()
