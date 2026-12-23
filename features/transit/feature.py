# The transit feature's pre script (tools/features.py runs it): RELAY_HOST and RELAY_TOKEN (the relay: relay/relay.py,
# docs/use/relay.ko.md, and its shared token) from secrets.env into transit_secret.h in the build dir. Optional: without
# either one (CI) the views and the takeover stay off ("no_token"). The token is a threshold, not a secret (it travels
# in plain HTTP), but it is not committed either. Messages never echo it.
import os, re, sys
Import("env")  # noqa: F821

ALLOWED = re.compile(r"^[A-Za-z0-9_-]{8,128}$")
HOST = re.compile(r"^[A-Za-z0-9.-]{1,100}(:[0-9]{1,5})?$")
vals = {"RELAY_TOKEN": "", "RELAY_HOST": ""}
path = os.path.join(env["PROJECT_DIR"], "secrets.env")  # noqa: F821
if os.path.isfile(path):
    with open(path, encoding="utf-8") as f:
        for line in f:
            k, _, v = line.rstrip("\r\n").partition("=")
            if k in vals:
                vals[k] = v
# An environment variable wins over the file, for one build with another relay (e.g. a device in another house):
#   RELAY_HOST=relay.example.com RELAY_TOKEN=... pio run -e <env>
for k in vals:
    vals[k] = os.environ.get(k, vals[k])
tok, host = vals["RELAY_TOKEN"], vals["RELAY_HOST"]
if tok and not ALLOWED.match(tok):
    sys.stderr.write("transit feature.py: RELAY_TOKEN must be 8..128 characters from A-Za-z0-9_-\n")
    env.Exit(1)  # noqa: F821
if host and not HOST.match(host):
    sys.stderr.write("transit feature.py: RELAY_HOST must be a host name (A-Za-z0-9.-, optional :port)\n")
    env.Exit(1)  # noqa: F821
if not host:
    tok = ""   # nowhere to ask: the views stay empty
d = env.subst("$BUILD_DIR")  # noqa: F821
os.makedirs(d, exist_ok=True)
text = '#pragma once\n#define TRANSIT_TOKEN "%s"\n#define TRANSIT_HOST "%s"\n' % (tok, host)
hdr = os.path.join(d, "transit_secret.h")
if not os.path.isfile(hdr) or open(hdr, encoding="utf-8").read() != text:
    with open(hdr, "w", encoding="utf-8") as f:
        f.write(text)
env.Append(CPPPATH=[d])  # noqa: F821
