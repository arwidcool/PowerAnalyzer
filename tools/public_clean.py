"""public_clean.py - keep private data of the build PC out of this public repository.

    python tools/public_clean.py check    list what is left, exit 1 when something must be fixed
    python tools/public_clean.py fix      repair it, then list what is left

Looks at every tracked text file. Records (logs, reports, notes, data): user folder, project folder on the
synced drive, chip UID, MAC, LAN address, SSH key and programmer serial are replaced. Scripts and code: paths
become ~ or relative to the script; LAN addresses and serials are listed for information only.
Only the matched strings change, line endings stay. Standard library only.
"""
import functools
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

RECORD = {".txt", ".log", ".md", ".csv", ".html", ".json", ".jsonl", ".ev", ".t0", ".patch", ".tel", ""}
BINARY = {".png", ".jpg", ".jpeg", ".gif", ".pdf", ".bin", ".woff", ".woff2", ".ttf", ".ico", ".zip", ".pafw", ".wsm"}
KEEP = {"tools/public_clean.py"}
WORKING = "firmware/tools/wlink_serials.txt"   # the flash scripts read it: listed, never changed

SEP = r"(?:\\\\|\\|/)+"
GAP = r"(?: |%20)"
USER = re.compile(r"(?i)(?:\b[A-Z]:" + SEP + r"|(?<![A-Za-z0-9_.])(?:/mnt)?/c/)Users" + SEP +
                  r"(?!(?:Public|me|name|user)\b)[A-Za-z0-9_-]{2,}(?:\.[A-Za-z0-9_-]+)*")
DRIVE = (r"(?:file:///)?(?:\b[A-Z]:" + SEP + r"|(?:/mnt)?/g/)Other" + GAP + "computers" + SEP + "Main" + GAP + "PC"
         r"(?:" + SEP + r"[^\\/\"'\n<>|]{1,30}?" + GAP + "Module)?(?:" + SEP + "SMU)?")
GDRIVE = re.compile("(?i)" + DRIVE)
SLUG = re.compile(r"G--Other-computers-[A-Za-z0-9-]+")
LAN = (r"(?<![0-9.])(?:192\.168\.\d{1,3}\.\d{1,3}|172\.(?:1[6-9]|2\d|3[01])\.\d{1,3}\.\d{1,3}|"
       r"100\.(?:6[4-9]|[7-9]\d|1[01]\d|12[0-7])\.\d{1,3}\.\d{1,3})(?![0-9])(?!\.\d)")
LAN_RE = re.compile(LAN)
EXAMPLE = "192.168.1.50"
EXAMPLES = {EXAMPLE, "192.168.1.47", "192.168.1.8", "192.168.1.9", "192.168.1.90"}   # made up, used by tests and docs
LOGIN = re.compile(r"\b(?!user@)[a-z][a-z0-9_-]{0,30}@(?=" + LAN + ")")
# every repeat is bounded: records hold base64 lines of megabytes
SSHKEY = re.compile(r"(?i)(?:(?:~|\b[A-Z]:|<[a-z]{1,8}>)[\\/](?:[A-Za-z0-9_.-]{1,40}[\\/]){0,6})?\.ssh[\\/]id_[A-Za-z0-9_]{1,40}"
                    r"|\bid_(?:rsa|ed25519)_[A-Za-z0-9_]{1,40}")
MAC = re.compile(r"(?<![0-9A-Fa-f:-])[0-9A-Fa-f]{2}([:-])(?:[0-9A-Fa-f]{2}\1){4}[0-9A-Fa-f]{2}(?![0-9A-Fa-f:-])")
UID = re.compile(r"\bUID [0-9A-F]{8}-[0-9A-F]{8}-[0-9A-F]{8}\b")
NOUID = "UID XXXXXXXX-XXXXXXXX-XXXXXXXX"
IDN = re.compile(r"(?<=PowerAnalyzer,SMU V1\.0,)[0-9A-F]{16}(?=,)")   # the unit's serial number in *IDN?, made from the UID


def git(*args):
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    return subprocess.run(["git", "--no-optional-locks", "-C", ROOT, *args], capture_output=True, check=True,
                          timeout=60, creationflags=flags).stdout.decode("utf-8", "replace")


@functools.lru_cache(maxsize=None)
def serials():
    """The programmer serials of this PC, from the table the flash scripts read."""
    try:
        with open(os.path.join(ROOT, "firmware", "tools", "wlink_serials.txt"), encoding="utf-8") as f:
            rows = [line.split() for line in f if not line.startswith("#")]
    except OSError:
        return []
    return [r[1] for r in rows if len(r) > 1 and re.fullmatch(r"[0-9A-Fa-f]{12}", r[1])]


def real_mac(m):
    first = int(m[0][:2], 16)
    return not first & 3 and set(m[0]) - set("0:-")   # not multicast, made up (locally administered) or zero


def record(path, text):
    """Replace in a record file. Order matters: the login and key rules look at the address before it changes."""
    if path.startswith("firmware/main-h417/pc/board/"):   # the screen board: keep its links working
        text = re.sub("(?i)" + DRIVE + SEP + "PowerAnalyzer" + SEP + "firmware" + SEP + "main-h417" + SEP + "pc" +
                      SEP + "board" + SEP, "", text)
    text = GDRIVE.sub("<smu>", text)
    text = SLUG.sub("<project>", text)
    text = SSHKEY.sub("<ssh-key>", text)
    text = USER.sub("~", text)
    text = LOGIN.sub("user@", text)
    text = LAN_RE.sub(lambda m: m[0] if m[0] in EXAMPLES else EXAMPLE, text)
    text = MAC.sub(lambda m: m[1].join(["00"] * 6) if real_mac(m) else m[0], text)
    text = UID.sub(NOUID, text)
    text = IDN.sub("X" * 16, text)
    for s in serials():
        text = text.replace(s, "<serial>")
    return text


def insert_import(text, first_use):
    """`import os` before its first use, at top level."""
    if re.search(r"(?m)^(?:import [^\n#]*\bos\b|from os import)", text[:first_use]):
        return text
    at = None
    for m in re.finditer(r"(?m)^(?:import|from)[ \t]+(?!__future__)", text):
        at = m.start()
        break
    if at is None or at > first_use:
        at = text.rfind("\n", 0, first_use) + 1
    eol = "\r\n" if "\r\n" in text else "\n"
    return text[:at] + "import os" + eol + text[at:]


def script_path(path, rest):
    """A path inside the repository as an expression relative to the script at `path`."""
    rel = os.path.relpath(rest.rstrip("/") or ".", os.path.dirname(path) or ".").replace("\\", "/")
    rel = "" if rel == "." else rel
    if rel and rest.endswith("/"):
        rel += "/"
    return 'os.path.join(os.path.dirname(os.path.abspath(__file__)), "%s")' % rel


def python_code(path, text):
    used = []

    def user(m):
        used.append(m.start())
        return 'os.path.expanduser("~%s")' % re.sub(r"\\+", "/", m["rest"])

    def repo(m):
        used.append(m.start())
        return script_path(path, re.sub(r"\\+", "/", m["rest"] or ""))

    literal = r"(?<![A-Za-z0-9_])[rR]?(?P<q>[\"'])"
    text = re.sub(literal + "(?:" + USER.pattern[4:] + r")(?P<rest>(?:[\\/][^\"'\n]*)?)(?P=q)", user, text,
                  flags=re.I)
    text = re.sub(literal + "(?:" + DRIVE + ")" + SEP + "PowerAnalyzer(?:" + SEP + r"(?P<rest>[^\"'\n]*))?(?P=q)",
                  repo, text, flags=re.I)
    return insert_import(text, min(used)) if used else text


def shell_code(path, text):
    def repo(m):
        rel = os.path.relpath(m["rest"] or ".", os.path.dirname(path) or ".").replace("\\", "/")
        return '%s$(cd "$(dirname "$0")" && pwd -W)/%s%s' % (m["q"], rel, m["q"])

    text = re.sub(r"(?P<q>\")(?:" + DRIVE + ")" + SEP + "PowerAnalyzer(?:" + SEP + r"(?P<rest>[^\"\n]*))?\"", repo,
                  text, flags=re.I)
    return USER.sub("$HOME", text)


def node_code(text):
    return re.sub(r"(createRequire\()(?P<q>[\"'])(?:" + USER.pattern[4:] + r")(?P<rest>[^\"'\n]*)(?P=q)",
                  lambda m: "%s(process.env.USERPROFILE || process.env.HOME) + '%s'" % (m[1], m["rest"]), text,
                  flags=re.I)


def repair(path, ext, text):
    if ext in RECORD:
        return record(path, text)
    if ext == ".py":
        return python_code(path, text)
    if ext == ".sh":
        return shell_code(path, text)
    if ext == ".mjs":
        return node_code(text)
    return text


def findings(ext, line):
    """(kind, must fix) for one line."""
    out = []
    if USER.search(line):
        out.append(("user folder", True))
    if GDRIVE.search(line) or SLUG.search(line):
        out.append(("synced drive path", True))
    if SSHKEY.search(line):
        out.append(("ssh key", True))
    name = os.environ.get("USERNAME") or os.environ.get("USER")
    if name and len(name) > 2 and not out and re.search(r"(?<![A-Za-z0-9_])%s(?![A-Za-z0-9_])" % re.escape(name), line):
        out.append(("user name", True))
    lan = [a for a in LAN_RE.findall(line) if a not in EXAMPLES]
    if lan:
        out.append(("LAN address", ext in RECORD))
    if any(s in line for s in serials()):
        out.append(("programmer serial", ext in RECORD))
    if any(real_mac(m) for m in MAC.finditer(line)):
        out.append(("MAC", ext in RECORD))
    if UID.search(line) and NOUID not in line:
        out.append(("chip UID", True))
    if IDN.search(line):
        out.append(("unit serial number", ext in RECORD))
    return out


def maybe(text):
    """A cheap look before the patterns: most files hold nothing."""
    low = text.lower()
    name = os.environ.get("USERNAME") or os.environ.get("USER") or ""
    marks = ["users", "other", "id_", "192.168", "172.", "100.", "uid ", "smu v1.0,", "g--", *serials()]
    return (any(m.lower() in low for m in marks) or bool(name) and name in text or MAC.search(text) is not None)


def main():
    if len(sys.argv) != 2 or sys.argv[1] not in ("check", "fix"):
        sys.exit(__doc__)
    fail, info, changed = [], [], 0
    for path in git("ls-files", "-z").split("\0"):
        ext = os.path.splitext(path)[1].lower()
        full = os.path.join(ROOT, path)
        if not path or path in KEEP or ext in BINARY or not os.path.isfile(full):
            continue
        with open(full, "rb") as f:
            raw = f.read()
        if b"\0" in raw:
            continue
        text = raw.decode("utf-8", "surrogateescape")   # any byte goes back as it came
        if not maybe(text):
            continue
        if sys.argv[1] == "fix" and path != WORKING:
            new = repair(path, ext, text)
            if new != text:
                with open(full, "wb") as f:
                    f.write(new.encode("utf-8", "surrogateescape"))
                text, changed = new, changed + 1
        for n, line in enumerate(text.split("\n"), 1):
            for kind, must in findings(".sh" if path == WORKING else ext, line):
                (fail if must else info).append((path, n, kind))
    for title, rows in (("information", info), ("to fix", fail)):
        by_file = {}
        for path, n, kind in rows:
            by_file.setdefault((path, kind), []).append(n)
        for (path, kind), lines in sorted(by_file.items()):
            if title == "to fix" or len(sys.argv) > 1:
                print("%s: %s: %s: line %s%s" % (title, path, kind, ", ".join(map(str, lines[:5])),
                                                 " and %d more" % (len(lines) - 5) if len(lines) > 5 else ""))
    if sys.argv[1] == "fix":
        print("changed %d files" % changed)
    print("to fix: %d lines, information: %d lines" % (len(fail), len(info)))
    sys.exit(1 if fail else 0)


if __name__ == "__main__":
    main()
