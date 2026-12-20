#!/usr/bin/env python3
"""Doxygen's input filter for the platform's headers (docs/api/Doxyfile).

Usage: doxyfilter.py HEADER > as Doxygen reads it
The headers have plain // comments, prose that says why; this marks them for
Doxygen, so that they stay as they are:
  - the file's first comment, and any outside of a declaration that a blank
    line follows, is the file's;
  - one right above a declaration is the declaration's;
  - one after code on its line, and the lines that go on with it below, is
    what stands before it (///<).
Text is text: what Doxygen would take for a command, HTML or a link is
escaped, but for the few commands in COMMANDS, for a header that wants them.
  - one above a lone #define that a declaration follows at once, as a size
    and the function that fills it, is the declaration's: the two change places.
Lines stay on their lines but for that, so that links to the source are right.
"""

import os
import re
import sys

COMMANDS = r"(?:param|return|note|warning|see|ref|code|endcode)\b"


def comment_at(line):
    """Where the line's // starts, outside of strings; -1 without one."""
    quote, i = None, 0
    while i < len(line):
        c = line[i]
        if quote:
            if c == "\\":
                i += 1
            elif c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif line.startswith("//", i):
            return i
        i += 1
    return -1


def escape(text):
    text = re.sub(r"\\|@(?!" + COMMANDS + ")", lambda m: "\\" + m.group(0), text)
    text = re.sub(r"[<>#&%$]", lambda m: "\\" + m.group(0), text)
    return text.replace("`", "&lsquo;")  # else it quotes up to the next one


def column(line, at):
    return len(line[:at].expandtabs(4))


def depth_after(depth, code):
    code = re.sub(r"\"(\\.|[^\"])*\"|'(\\.|[^'])*'", "", code)
    return depth + code.count("{") - code.count("}")


def define_end(lines, i):
    """The line after the #define at i, and whether i has one."""
    if i >= len(lines) or not lines[i].startswith("#define"):
        return i
    while lines[i].endswith("\\"):
        i += 1
    return i + 1


def convert(lines, name):
    out, depth, file_doc = [], 0, False
    trailing = None  # the column of the comment after code that the line above has
    i = 0
    while i < len(lines):
        line = lines[i]
        at = comment_at(line)
        if at < 0:
            out.append(line)
            depth = depth_after(depth, line)
            trailing = None
            i += 1
            continue
        code, text = line[:at], line[at + 2:]
        if code.strip():
            depth = depth_after(depth, code)
            if code.rstrip().endswith("{"):  # about what it opens, or its first member: neither
                out.append(line)
                trailing = None
            else:
                out.append(code + "///<" + escape(text))
                trailing = column(line, at)
            i += 1
            continue
        if trailing is not None and column(line, at) >= trailing:
            out.append(code + "///<" + escape(text))
            i += 1
            continue
        trailing = None
        end = i
        while end < len(lines) and lines[end].lstrip().startswith("//"):
            end += 1
        block = lines[i:end]
        after = define_end(lines, end)
        if depth == 0 and file_doc and after > end and after < len(lines) and re.match(r"[a-z]", lines[after]) \
                and not lines[after].startswith("extern"):
            lines[i:after] = lines[end:after] + block
            continue
        # The file's: its first, and those that stand alone.
        alone = end == len(lines) or not lines[end].strip() or lines[end].startswith(("#include", "#endif"))
        of_file = depth == 0 and (not file_doc or alone)
        if alone and not of_file:
            out += block
            i = end
            continue
        if of_file:  # on the blank line above, as there is one
            if out and not out[-1].strip():
                out.pop()
            out.append("/// @file " + name)
        for b in block:
            indent, t = b.split("//", 1)
            out.append(indent + "///" + ("" if re.match(r"\s*-{4}", t) else escape(t)))
        file_doc = file_doc or of_file
        i = end
    return out


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    with open(sys.argv[1], encoding="utf-8") as f:
        lines = f.read().split("\n")
    # The library's directory too: names like main.h may be there twice.
    name = "/".join(os.path.abspath(sys.argv[1]).split(os.sep)[-2:])
    sys.stdout.write("\n".join(convert(lines, name)))


if __name__ == "__main__":
    main()
