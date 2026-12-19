"""Model I/III BASIC programs as LS-DOS 6's BASIC takes them (bd k3o.33).

A program SAVEd by the Model III's BASIC is tokens that LS-DOS's BASIC
(Microsoft's BASIC 5 for the Model 4) reads as other words. basic6() gives it
as text, which that BASIC loads, with what the two do differently put in
its terms:

  - PRINT@ counts 64 columns there, 80 here: PRINT@(row,column).
  - Only a name's first two characters count there, all of them here: the
    rest goes, and with it names that are words of the newer BASIC.
  - IF without THEN before its statement gets one; CLEAR's string space goes.
  - Words need spaces around them here.

A FOR has one NEXT here, any number there: a program with more NEXTs than FORs
is refused too. A FOR that starts past its end runs once there and not at all here: that is
left as it is, for a fix where it matters.

SET, RESET, POINT, USR and the Model III's memory (PEEK, POKE, VARPTR, the
cassette) are not there: a program using one is refused, unless the fixes
replace those lines. A fix is "NAME/EXT LINE text", the line in the newer
BASIC's terms, without text to leave it out, or with a + before LINE to add one.
"""
import re

# The Model III's tokens, 80h to FBh.
TOKENS = """END FOR RESET SET CLS CMD RANDOM NEXT DATA INPUT DIM READ LET GOTO RUN IF RESTORE GOSUB
RETURN REM STOP ELSE TRON TROFF DEFSTR DEFINT DEFSNG DEFDBL LINE EDIT ERROR RESUME OUT ON OPEN FIELD GET
PUT CLOSE LOAD MERGE NAME KILL LSET RSET SAVE SYSTEM LPRINT DEF POKE PRINT CONT LIST LLIST DELETE AUTO
CLEAR CLOAD CSAVE NEW TAB( TO FN USING VARPTR USR ERL ERR STRING$ INSTR POINT TIME$ MEM INKEY$ THEN NOT
STEP + - * / [ AND OR > = < SGN INT ABS FRE INP POS SQR RND LOG EXP COS SIN TAN ATN PEEK CVI CVS CVD EOF
LOC LOF MKI$ MKS$ MKD$ CINT CSNG CDBL FIX LEN STR$ VAL ASC CHR$ LEFT$ RIGHT$ MID$ '""".split()
OPERATORS = set("+-*/[>=<")
IN_EXPRESSIONS = OPERATORS | set(TOKENS[TOKENS.index("TAB("):TOKENS.index("THEN")]) | {"NOT", "AND", "OR"} | \
    set(TOKENS[TOKENS.index("SGN"):TOKENS.index("'")])
NOT_THERE = {"SET", "RESET", "POINT", "USR", "VARPTR", "PEEK", "POKE", "CMD", "CLOAD", "CSAVE", "OUT", "INP"}
SIGNS = bytes.maketrans(b"\xcd\xce", b"+-")
LAST_LINE = 65529
LONGEST = 250  # of a line BASIC loads, its number included: 255 less some room

# A piece of a line: its kind (word, text, raw: a comment or DATA, string,
# number, name, sign) and its text.


class BasicError(Exception):
    pass


def pieces(code):
    """The pieces of a line's bytes."""
    out, at = [], 0
    while at < len(code):
        c = code[at]
        if c == 0x22:
            end = code.find(b'"', at + 1)
            end = len(code) if end < 0 else end + 1
            out.append(("string", code[at:end].decode("latin-1")))
            at = end
        elif 0x80 <= c < 0x80 + len(TOKENS):
            word = TOKENS[c - 0x80]
            at += 1
            if word in ("REM", "'"):
                out += [("word", word), ("raw", code[at:].decode("latin-1"))]
                at = len(code)
            elif word == "DATA":
                end, quoted = at, False
                while end < len(code) and (quoted or code[end] != 0x3a):
                    quoted ^= code[end] == 0x22
                    end += 1
                out += [("word", word), ("raw", " " + code[at:end].decode("latin-1").lstrip())]
                at = end
            else:
                out.append(("word", word))
        else:
            # An exponent's sign is a token too: CDh +, CEh -.
            m = re.match(rb"(\d+\.?\d*|\.\d+)([ED][\xcd\xce]?\d+)?[!#%]?|[A-Z][A-Z0-9]*[$%!#]?| +", code[at:])
            text = m.group().translate(SIGNS).decode() if m else chr(c)
            kind = "sign" if not m else "name" if text[0].isalpha() else "space" if text[0] == " " else "number"
            if kind == "sign" and c in b"\n\r":
                kind = "space"
            if kind != "space":
                out.append((kind, text))
            at += len(text)
    return out


def program(data):
    """The lines of a saved program: number, pieces."""
    if data[:1] != b"\xff":
        raise BasicError("not a BASIC program in tokens")
    at = 1
    while len(data) >= at + 4 and (data[at] or data[at + 1]):
        end = data.index(0, at + 4)
        yield data[at + 2] | data[at + 3] << 8, pieces(data[at + 4:end])
        at = end + 1


def closing(line, at, ends):
    """Where the expression from `at` on ends: at one of `ends`, at depth 0."""
    depth = 0
    for i in range(at, len(line)):
        kind, text = line[i]
        if depth == 0 and text in ends:
            return i
        if kind == "sign":
            depth += (text == "(") - (text == ")")
        elif text == "TAB(":
            depth += 1
    raise BasicError("an expression without an end")


def condition_end(line, at):
    """Where IF's condition from `at` on ends: at a statement's word, or at a
    name right after a value, which an assignment without LET starts."""
    value = False
    for i in range(at, len(line)):
        kind, text = line[i]
        if kind == "word" and text not in IN_EXPRESSIONS or kind == "name" and value:
            return i
        if text == ":":
            break
        value = kind in ("name", "number", "string") or text == ")"
    raise BasicError("an IF without its statement")


def converted(line):
    out, at = [], 0
    while at < len(line):
        kind, text = line[at]
        after = line[at + 1] if at + 1 < len(line) else ("", "")
        at += 1
        if kind == "word" and text in ("PRINT", "LPRINT") and after[1] == "@":
            end = closing(line, at + 1, (",",))
            place = converted(line[at + 1:end])
            at = end
            out += [(kind, text), ("sign", "@"), ("sign", "(")]
            if len(place) == 1 and place[0][0] == "number":
                n = int(place[0][1])
                out += [("number", str(n // 64)), ("sign", ","), ("number", str(n % 64))]
            else:
                out += [("word", "INT"), ("sign", "("), ("sign", "(")] + place + \
                    [("sign", ")"), ("word", "/"), ("number", "64"), ("sign", ")"), ("sign", ","), ("sign", "(")] + \
                    place + [("sign", ")"), ("word", "AND"), ("number", "63")]
            out.append(("sign", ")"))
        elif kind == "word" and text == "IF":
            end = condition_end(line, at)
            out += [(kind, text)] + converted(line[at:end])
            at = end
            if end < len(line) and line[end][1] not in ("THEN", "GOTO"):
                out.append(("word", "THEN"))
        elif kind == "word" and text == "CLEAR" and after[0] == "number":
            out.append((kind, text))
            at += 1
        elif kind == "word" and text == "ELSE":  # kept there as ":ELSE"
            while out and out[-1] == ("sign", ":"):
                out.pop()
            out.append((kind, text))
        elif kind == "word" and text == "REM" and after[1].startswith("\xfb"):  # ' is kept as ":REM'"
            if out and out[-1] == ("sign", ":"):
                out.pop()
            out += [("word", "'"), ("raw", after[1][1:])]
            at += 1
        elif kind == "word" and text == "[":
            out.append((kind, "^"))
        elif kind == "name":
            m = re.match(r"([A-Z][A-Z0-9]?)[A-Z0-9]*([$%!#]?)$", text)
            out.append((kind, m.group(1) + m.group(2)))
        else:
            out.append((kind, text))
    return out


def written(line):
    text = ""
    for i, (kind, piece) in enumerate(line):
        if text and kind not in ("raw", "sign") and piece not in OPERATORS and piece != "^":
            # FN and its name are one; a word or a name needs a space.
            wide = kind == "word" or line[i - 1][0] == "word" and line[i - 1][1] not in OPERATORS | {"^", "TAB("}
            if line[i - 1][1] != "FN" and text[-1] != " " and (wide or text[-1].isalnum() and piece[0].isalnum()):
                text += " "
        text += piece
    return text


def read_fixes(text):
    fixes = {}
    for line in text.splitlines():
        if line.strip() and not line.startswith("#"):
            name, number, *new = line.split(None, 2)
            fixes.setdefault(name, {})[number] = new[0] if new else None
    return fixes


def basic6(data, fixes=None):
    """The program as a text file of LS-DOS 6's BASIC."""
    fixes = dict(fixes or {})
    added = {int(n): text for n, text in fixes.items() if n.startswith("+")}
    fixes = {int(n): text for n, text in fixes.items() if not n.startswith("+")}
    lines = dict(added)
    for number, line in program(data):
        if number in lines:
            raise BasicError("line %d twice" % number)
        if number in fixes:
            text = fixes.pop(number)
            if text is None:
                continue
        else:
            where = "line %d: " % number
            lacks = sorted({t for k, t in line if k == "word"} & NOT_THERE)
            if lacks:
                raise BasicError(where + "LS-DOS's BASIC has no " + ", ".join(lacks))
            if number > LAST_LINE:
                raise BasicError(where + "over %d, the last" % LAST_LINE)
            try:
                text = written(converted(line))
            except BasicError as e:
                raise BasicError(where + str(e)) from e
        lines[number] = text
    if fixes:
        raise BasicError("no line %s to fix" % ", ".join(map(str, sorted(fixes))))
    out, loops = [], 0
    for number, text in sorted(lines.items()):
        text = "%d %s" % (number, text)
        if len(text) > LONGEST:
            raise BasicError("line %d is too long: %d characters" % (number, len(text)))
        code = re.sub(r"\b(DATA|REM)\b.*|'.*", "", re.sub(r'"[^"]*("|$)', '""', text))
        loops += len(re.findall(r"\bFOR\b", code)) - \
            sum(1 + m.count(",") for m in re.findall(r"\bNEXT\b((?: *,? *[A-Z][A-Z0-9]?\b)*)", code))
        if loops < 0:
            raise BasicError("line %d: a NEXT more than there are FORs" % number)
        out.append(text.encode("latin-1") + b"\r")
    return b"".join(out)
