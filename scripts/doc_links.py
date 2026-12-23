"""The tracked .md files (docs/reference/release-checklist.ko.md "문서"), stdlib only:
  - every relative Markdown link and <img src> points at a file that exists;
  - README.md, README.ko.md and docs/**/*.md (not docs/adr/, not docs/reference/release-checklist.ko.md, which are records
    and the rule's own text) describe the current state: no change dates, before/after labels, "changed" or "used to";
  - every docs/**/*.md is reachable from README.md or README.ko.md by links (a link to a directory reaches the .md directly in it);
  - a mermaid block sits only in docs/README.md (the documentation tree, at most 12 boxes) and docs/reference/architecture.md;
  - the Korean documents (*.ko.md) end their sentences in the polite form: no sentence ending in 다. that is not 니다.
    (code blocks, inline code, table rows and quotes are not checked), and a particle sits right after a Latin word,
    a number, inline code or a closing bracket, with no space ("`relay.py`는", not "`relay.py` 는"; code blocks not checked);
  - a Korean document is named X.ko.md (not docs/adr/) and calls the firmware a device ships with 순정, nothing else;
  - every English document X.md has a Korean version X.ko.md: both name each other above the first heading of level 2, and section by section they have the same
    heading level, code blocks (a mermaid block: only its number, its labels are translated), number of table rows, inline
    code and numbers written in digits. A Korean document links to the Korean version where there is one.
  python3 scripts/doc_links.py   (make doclinks)      python3 scripts/doc_links.py --selftest"""
import collections, pathlib, posixpath, re, subprocess, sys

# A month-day stamp (11-24; not a line range like :10-12), a full date, before/after labels, "changed" and "used to".
HISTORY = re.compile(r"(?:^|[^0-9:.\-])1[0-2]-[0-3][0-9](?![0-9])|\b20[0-9]{2}-[01][0-9]-[0-3][0-9]\b|(?:^|\s)(?:전|후):|바꿨다|원래|예전")
LINK = re.compile(r"\]\(([^)\s]+)\)|<img src=\"([^\"]+)\"")
MERMAID_OK = ("docs/README.md", "docs/README.ko.md", "docs/reference/architecture.md", "docs/reference/architecture.ko.md")
TREE_MAX = 12
HISTORY_FREE = ("docs/adr/", "docs/reference/release-checklist.ko.md")
# One name for the firmware a device ships with: 순정. 판매자 and 제조사 stay for the shop and the company themselves.
STOCK = re.compile(r"판매자(?!의 다운로드)|제조사 (?:펌웨어|이미지|파일|zip)")
# A sentence end: 다 then an optional (aside) then a full stop. 니다 is polite only after a ㅂ final (합니다, 습니다; not 아니다).
SENTENCE_END = re.compile(r"(.)(.)다(?:\([^()]*(?:\([^()]*\)[^()]*)*\))?\.(?=\s|$|\)|\*)")


# A particle split by a space from the Latin word, number, inline code or bracket it belongs to.
LOOSE_JOSA = re.compile(r"[A-Za-z0-9`)\]] (?:은|는|이|가|을|를|과|와|의|에서|에|으로|로|도|만)(?=[\s.,:;)]|$)")


def loose_particles(text):
    """(line number, the spaced particle) outside code blocks; inline code counts as one word ending in `."""
    fence = False
    for n, line in enumerate(text.split("\n"), 1):
        if line.lstrip().startswith("```"):
            fence = not fence
            continue
        if not fence:
            for m in LOOSE_JOSA.finditer(re.sub(r"`[^`]*`", "`x`", line)):
                yield n, m.group(0)


def plain(m):
    """True when the matched 다. ending is the plain form."""
    before, last = m.group(1), m.group(2)
    return not (last == "니" and 0 <= ord(before) - 0xAC00 < 11172 and (ord(before) - 0xAC00) % 28 == 17)


def plain_endings(text):
    """(line number, line) of each sentence in the plain form (…다. not …니다.) outside code blocks, table rows and quotes."""
    fence = False
    for n, line in enumerate(text.split("\n"), 1):
        if line.lstrip().startswith("```"):
            fence = not fence
            continue
        bare = line.lstrip()
        if fence or bare.startswith(("|", ">")):
            continue
        if any(plain(m) for m in SENTENCE_END.finditer(" " + re.sub(r"`[^`]*`", "", line))):
            yield n, line.strip()


def polite(rel):
    return rel.endswith(".ko.md")   # docs/adr/ are records and stay as written


def sections(text):
    """[(heading level, code blocks, table rows, inline code, digits)] of the text before the first heading and of each heading's part."""
    out, fence = [], None
    def new(level):
        out.append((level, [], [0], collections.Counter(), set()))
    new(0)
    for line in text.split("\n"):
        bare = line.strip()
        if fence is not None:
            if bare == "```":
                out[-1][1].append("mermaid" if fence[0] == "```mermaid" else "\n".join(fence))
                fence = None
            else:
                fence.append(line)
            continue
        if bare.startswith("```"):
            fence = [bare]
            continue
        h = re.match(r"(#+) ", line)
        if h:
            new(len(h.group(1)))
        _, _, rows, code, digits = out[-1]
        rows[0] += bare.startswith("|")
        line = re.sub(r"\]\([^)\s]*\)|<[^>]*>", "] ", line)   # link targets and tags
        code.update(re.findall(r"`+([^`]+)`+", line))
        digits |= set(re.findall(r"\d+(?:[.,:]\d+)*", re.sub(r"`+[^`]+`+", "", line)))
    return out


def pair_problems(en, ko, files):
    """What differs between X.md and its Korean version X.ko.md."""
    out = []
    for rel, other in ((en, ko), (ko, en)):
        if "](%s)" % posixpath.basename(other) not in files[rel].split("\n## ")[0]:
            out.append("%s: no link to %s at the top" % (rel, posixpath.basename(other)))
    a, b = sections(files[en]), sections(files[ko])
    if [s[0] for s in a] != [s[0] for s in b]:
        return out + ["%s: headings differ from %s (%d and %d, or another level)" % (ko, en, len(b) - 1, len(a) - 1)]
    for n, (x, y) in enumerate(zip(a, b)):
        for what, p, q in (("code blocks", x[1], y[1]), ("table rows", x[2], y[2]), ("inline code", x[3], y[3]), ("numbers", x[4], y[4])):
            if p != q:
                diff = "" if what in ("code blocks", "table rows") else ": only there %s, only here %s" % (sorted(p - q), sorted(q - p))
                out.append("%s: section %d (heading %d): %s differ from %s%s" % (ko, n, n, what, en, diff))
    return out


def targets(rel, text):
    """The repository paths the relative links of one file point at (anchors and URLs dropped)."""
    for m in LINK.finditer(text):
        t = (m.group(1) or m.group(2)).split("#")[0]
        if t and not re.match(r"[a-z]+:", t):
            yield m.group(1) or m.group(2), posixpath.normpath(posixpath.join(posixpath.dirname(rel), t))


def check(files, exists):
    """files: {path: text} of the tracked .md; exists(path): a file or directory is there. Returns the problem lines."""
    out = []
    for rel, text in sorted(files.items()):
        if rel in ("README.md", "README.ko.md") or (rel.startswith("docs/") and not rel.startswith(HISTORY_FREE)):
            for n, line in enumerate(text.split("\n"), 1):
                for h in HISTORY.finditer(line):
                    out.append("%s:%d: history %r (describe the current state)" % (rel, n, h.group(0).strip()))
        for raw, t in targets(rel, text):
            if not exists(t):
                out.append("%s: %s" % (rel, raw))
            t_ko = t[:-3] + ".ko.md"
            if (polite(rel) or rel.startswith("docs/adr/")) and t.endswith(".md") and t_ko in files and t_ko != rel:
                out.append("%s: %s has a Korean version, link to that" % (rel, raw))
        # personal/ is a private copy's own folder: its owner picks the language
        if not polite(rel) and not rel.startswith(("docs/adr/", "personal/")) and rel[:-3] + ".ko.md" not in files:
            out.append("%s: no Korean version (%s.ko.md); a Korean document is named X.ko.md" % (rel, rel[:-3]))
        if rel.endswith(".ko.md") and rel[:-6] + ".md" in files:
            out += pair_problems(rel[:-6] + ".md", rel, files)
        if polite(rel):
            out += ["%s:%d: plain 다. ending (write 합니다체): %s" % (rel, n, l[:60]) for n, l in plain_endings(text)]
            out += ["%s:%d: call it 순정, not %r" % (rel, n, m.group(0)) for n, l in enumerate(text.split("\n"), 1) for m in STOCK.finditer(l)]
            out += ["%s:%d: a space before the particle %r" % (rel, n, j) for n, j in loose_particles(text)]
        blocks = re.findall(r"```mermaid\n(.*?)```", text, re.S)
        if blocks and rel not in MERMAID_OK:
            out.append("%s: a mermaid block belongs in docs/README.md or docs/reference/architecture.md" % rel)
        if rel in ("docs/README.md", "docs/README.ko.md"):
            boxes = sum(len(re.findall(r'^\s*\w+\["', b, re.M)) for b in blocks)
            if not blocks or boxes > TREE_MAX:
                out.append("%s: the documentation tree is one mermaid block of at most %d boxes (has %d)" % (rel, TREE_MAX, boxes))
    seen, todo = set(), ["README.md", "README.ko.md"]
    while todo:
        cur = todo.pop()
        if cur in seen or cur not in files:
            continue
        seen.add(cur)
        for _, t in targets(cur, files[cur]):
            todo += [f for f in files if f == t or posixpath.dirname(f) == t]
    out += ["%s: no link from README.md leads here" % f for f in sorted(files) if f.startswith("docs/") and f not in seen]
    return out


def selftest():
    ok = {"README.md": "[k](README.ko.md) [d](docs/README.md) [r](docs/use/relay.ko.md) [adr](docs/adr/)", "README.ko.md": "[e](README.md)", "docs/README.md": '```mermaid\nflowchart TD\n  a["x"]\n```\n[a](a.md)', "docs/a.md": "[k](a.ko.md)", "docs/a.ko.md": "[e](a.md)"}
    ok["docs/README.md"] = "[k](README.ko.md)\n" + ok["docs/README.md"]
    ok["docs/README.ko.md"] = ok["docs/README.md"].replace("README.ko.md", "README.md").replace("a.md", "a.ko.md")
    assert check(ok, lambda p: True) == [], check(ok, lambda p: True)
    bad = check(dict(ok, **{"docs/b.md": "x 11-24 and [gone](nope.md)", "docs/c.md": "```mermaid\nflowchart TD\n```"}), lambda p: p != "docs/nope.md")
    for want in ("docs/b.md:1: history", "docs/b.md: nope.md", "docs/c.md: a mermaid block", "docs/b.md: no link", "docs/c.md: no link"):
        assert any(b.startswith(want) for b in bad), (want, bad)
    big = '```mermaid\nflowchart TD\n' + "".join('  n%d["x"]\n' % i for i in range(TREE_MAX + 1)) + "```"
    assert any("at most" in b for b in check(dict(ok, **{"docs/README.md": big + "[a](a.md)"}), lambda p: True))
    assert [b for b in check(dict(ok, **{"docs/adr/0001.md": "원래 11-24"}), lambda p: True)] == [], "an ADR is a record"
    ko = dict(ok, **{"docs/use/relay.ko.md": "기기는 HTTP만 보냅니다. 중계가 나머지를 맡습니다."})
    assert check(ko, lambda p: True) == [], "합니다체 passes"
    ko_ok = "`한다.`는 코드다\n| 칸 | 짧은 조각이다. |\n> 인용이다.\n```\n코드 안이다.\n```\n마지막은 됩니다."
    assert check(dict(ok, **{"docs/use/relay.ko.md": ko_ok}), lambda p: True) == [], "code, table rows and quotes are skipped"
    bad = check(dict(ok, **{"docs/use/relay.ko.md": "기기는 HTTP만 보낸다. 중계가 맡습니다.\n- 목록도 본다.\n규칙은 이것이 아니다.\n"
                                              "근거를 적는다(`board.h` 참고). 끝은 됩니다(예: 하나).\n"}), lambda p: True)
    assert len([b for b in bad if "plain" in b]) == 4, bad
    stock = "판매자 펌웨어와 제조사 이미지입니다. 판매자의 다운로드 드라이브와 제조사 저장소입니다."
    bad = check(dict(ok, **{"docs/use/relay.ko.md": stock}), lambda p: True)
    assert len(bad) == 2 and all("순정" in b for b in bad), bad
    josa_ok = "`relay.py`는 GeekMagic과 ESP8266은 [중계](a.md)에 (0.01°)로 이 문서는 바다 이 값\n```\nrelay.py 는 코드\n```"
    assert check(dict(ok, **{"docs/use/relay.ko.md": josa_ok}), lambda p: True) == [], "joined particles pass"
    josa_bad = "`relay.py` 는 됩니다.\nGeekMagic 과 됩니다.\nESP8266 은 됩니다.\n[중계](a.md) 에 됩니다.\n| `x` 로 |\n(괄호) 를 됩니다."
    bad = [b for b in check(dict(ok, **{"docs/use/relay.ko.md": josa_bad}), lambda p: True) if "particle" in b]
    assert len(bad) == 6, bad
    en = "# T\n\n[k](p.ko.md)\n\n## A\n\nUse `x` 3 times.\n\n```sh\nrun x\n```\n\n| a | `b` |\n|---|---|\n| 1 | 2 |\n"
    kr = "# 제목\n\n[e](p.md)\n\n## 가\n\n`x`를 3번 씁니다.\n\n```sh\nrun x\n```\n\n| 가 | `b` |\n|---|---|\n| 1 | 2 |\n"
    pair = lambda e, k: check(dict(ok, **{"README.md": ok["README.md"] + " [p](docs/p.md)", "docs/p.md": e, "docs/p.ko.md": k}), lambda p: True)
    assert pair(en, kr) == [], pair(en, kr)
    for old, new, want in (("run x", "run y", "code blocks"), ("|---|---|\n", "", "table rows"), ("`x`를", "`y`를", "inline code"),
                           ("3번", "4번", "numbers"), ("## 가", "### 가", "headings"), ("[e](p.md)", "", "no link to p.md")):
        bad = pair(en, kr.replace(old, new))
        assert len(bad) == 1 and want in bad[0], (want, bad)
    bad = check(dict(ok, **{"docs/README.md": ok["docs/README.md"] + " [p](p.md)", "docs/p.md": en, "docs/p.ko.md": kr, "docs/adr/1.md": "[p](../p.md)"}), lambda p: True)
    assert len(bad) == 1 and "has a Korean version" in bad[0], bad
    bad = check({k: v for k, v in ok.items() if k != "docs/a.ko.md"}, lambda p: True)
    assert len(bad) == 1 and bad[0].startswith("docs/a.md: no Korean version"), bad
    assert not check(dict(ok, **{"personal/a.md": "x"}), lambda p: True)
    print("doclinks selftest ok")


def main():
    root = pathlib.Path(__file__).resolve().parent.parent
    # Tracked (and new, not ignored) files only: ignored downloads (.pio, node_modules, vscode/.vscode-test) carry their own broken links.
    names = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "*.md"], cwd=root, capture_output=True, text=True, check=True).stdout
    files = {f: (root / f).read_text(encoding="utf-8") for f in names.split("\0") if f and (root / f).exists()}
    bad = check(files, lambda p: (root / p).exists())
    print("\n".join(bad))
    print("doclinks: %s" % ("ok" if not bad else "%d problems" % len(bad)))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    selftest() if sys.argv[1:] == ["--selftest"] else main()
