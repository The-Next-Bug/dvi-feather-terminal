#!/usr/bin/env python3
"""Put the guide's versions together as the GitHub Pages site (bd lx7).

Usage: pages_site.py OUT RELEASES [DEV]
  OUT       the site's directory, made anew; it must not be there yet
  RELEASES  a directory for each release, named after its tag (v0.22.0), with
            the guide's ZIP in it (dvi-guide-<tag>.zip; up to v0.25.0
            dvi-terminal-<tag>-guide.zip)
  DEV       main's guide, as scripts/docs.sh leaves it

The site is made whole each time (.github/workflows/pages.yml), so nothing
is kept between deploys but the releases; which of them is the workflow's:
  <tag>/        each release's guide
  latest/       the newest release's, again
  latest-dev/   main's; without DEV, the newest release's
  versions.json what there is, for the guide's version picker (version.js)
  *.html        for each page under latest/, one that goes on to it: up to
                v0.22.0 the guide was at the root, and links to it still work
  404.html      for what is not there, or not any more
"""

import html
import json
import os
import re
import shutil
import sys
import tempfile
import zipfile

TAG = re.compile(r"v(\d+)\.(\d+)\.(\d+)$")  # a release's; not a pre-release's
GUIDE_ZIP = re.compile(r"dvi-guide-.*\.zip$|.*-guide\.zip$")
MDBOOK_OWN = {"404.html", "toc.html"}

GO_ON = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Moved</title>
<link rel="canonical" href="{to}">
<meta name="robots" content="noindex">
<script>location.replace({js} + location.search + location.hash);</script>
<meta http-equiv="refresh" content="1; url={to}">
</head>
<body><p>This page is now at <a href="{to}">{to}</a>.</p></body>
</html>
"""

NOT_FOUND = """<!DOCTYPE html>
<html lang="en">
<head><meta charset="utf-8"><title>No such page</title></head>
<body>
<h1>No such page</h1>
<p>It may have another name in another version of the guide, or be of a
release that is not kept here (each release on GitHub has its guide as a ZIP):
<a href="{base}latest/">the latest release's</a>,
<a href="{base}latest-dev/">the one in development</a>.</p>
</body>
</html>
"""


def unpack(path, dest):
    """The guide's ZIP without its one directory on top."""
    with tempfile.TemporaryDirectory(dir=os.path.dirname(dest)) as tmp:
        with zipfile.ZipFile(path) as z:
            z.extractall(tmp)
        top = os.listdir(tmp)
        if len(top) != 1 or not os.path.isfile(os.path.join(tmp, top[0], "index.html")):
            sys.exit(f"error: {path} is not a guide's ZIP")
        shutil.move(os.path.join(tmp, top[0]), dest)


def version_of(guide):
    """The version a guide says it is (docs.sh's version.txt)."""
    try:
        with open(os.path.join(guide, "version.txt"), encoding="utf-8") as f:
            return f.read().strip()
    except FileNotFoundError:
        return ""


def pages(guide):
    """A guide's own pages, as paths below it; not the API reference's."""
    for dirpath, dirs, files in os.walk(guide):
        if dirpath == guide and "api" in dirs:
            dirs.remove("api")
        for name in files:
            path = os.path.relpath(os.path.join(dirpath, name), guide)
            if name.endswith(".html") and path not in MDBOOK_OWN:
                yield path.replace(os.sep, "/")


def build(out, releases, dev=None, base="/dvi-feather-terminal/"):
    tags = sorted((t for t in os.listdir(releases) if TAG.match(t)),
                  key=lambda t: tuple(map(int, TAG.match(t).groups())), reverse=True)
    if not tags:
        sys.exit(f"error: no releases in {releases}")
    os.makedirs(out)
    for tag in tags:
        zips = [f for f in os.listdir(os.path.join(releases, tag)) if GUIDE_ZIP.match(f)]
        if len(zips) != 1:
            sys.exit(f"error: {tag} has {len(zips)} guide ZIPs")
        unpack(os.path.join(releases, tag, zips[0]), os.path.join(out, tag))
    newest = os.path.join(out, tags[0])
    shutil.copytree(newest, os.path.join(out, "latest"))
    if not dev:
        print(f"warning: no guide of main's: latest-dev is {tags[0]}'s", file=sys.stderr)
    shutil.copytree(dev or newest, os.path.join(out, "latest-dev"))

    dev_version = version_of(dev) if dev else tags[0]
    versions = [{"path": "latest", "name": f"latest ({tags[0]})"},
                {"path": "latest-dev", "name": "latest-dev" + (f" ({dev_version})" if dev_version else "")}]
    versions += [{"path": t, "name": t} for t in tags]
    with open(os.path.join(out, "versions.json"), "w", encoding="utf-8") as f:
        json.dump({"latest": tags[0], "versions": versions}, f, indent=1)

    for page in pages(newest):
        to = base + "latest/" + ("" if page == "index.html" else page)
        path = os.path.join(out, page)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write(GO_ON.format(to=html.escape(to), js=json.dumps(to)))
    with open(os.path.join(out, "404.html"), "w", encoding="utf-8") as f:
        f.write(NOT_FOUND.format(base=base))
    return tags


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    tags = build(*sys.argv[1:])
    print(f"site: latest is {tags[0]}; {len(tags)} release{'s' if len(tags) != 1 else ''}: {' '.join(tags)}")


if __name__ == "__main__":
    main()
