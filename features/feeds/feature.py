# The feeds feature's pre script (tools/features.py runs it): FEEDS_HOST and FEEDS_TOKEN (the self-hosted relay, relay/relay.py,
# and its RELAY_TOKEN) from secrets.env into feeds_secret.h in the build dir. Left out, they are RELAY_HOST and
# RELAY_TOKEN: one relay serves /t and /d/<adapter>, so one address sets both. Without a host or token the
# components show "-" ("no_host"). The token is a threshold, not a secret (plain HTTP); messages never echo it.
import os, re, sys
Import("env")  # noqa: F821

ALLOWED = re.compile(r"^[A-Za-z0-9_-]{8,128}$")
HOST = re.compile(r"^[A-Za-z0-9.-]{1,100}(:[0-9]{1,5})?$")
vals = {"FEEDS_TOKEN": "", "FEEDS_HOST": "", "RELAY_TOKEN": "", "RELAY_HOST": ""}
path = os.path.join(env["PROJECT_DIR"], "secrets.env")  # noqa: F821
if os.path.isfile(path):
    with open(path, encoding="utf-8") as f:
        for line in f:
            k, _, v = line.rstrip("\r\n").partition("=")
            if k in vals:
                vals[k] = v
for k in vals:   # an environment variable wins over the file (features/transit/feature.py)
    vals[k] = os.environ.get(k, vals[k])
tok = vals["FEEDS_TOKEN"] or vals["RELAY_TOKEN"]
host = vals["FEEDS_HOST"] or vals["RELAY_HOST"]
if tok and not ALLOWED.match(tok):
    sys.stderr.write("feeds feature.py: FEEDS_TOKEN must be 8..128 characters from A-Za-z0-9_-\n")
    env.Exit(1)  # noqa: F821
if host and not HOST.match(host):
    sys.stderr.write("feeds feature.py: FEEDS_HOST must be a host name (A-Za-z0-9.-, optional :port)\n")
    env.Exit(1)  # noqa: F821
if not host:
    tok = ""
d = env.subst("$BUILD_DIR")  # noqa: F821
os.makedirs(d, exist_ok=True)
text = '#pragma once\n#define FEEDS_TOKEN "%s"\n#define FEEDS_HOST "%s"\n' % (tok, host)
hdr = os.path.join(d, "feeds_secret.h")
if not os.path.isfile(hdr) or open(hdr, encoding="utf-8").read() != text:
    with open(hdr, "w", encoding="utf-8") as f:
        f.write(text)
env.Append(CPPPATH=[d])  # noqa: F821
