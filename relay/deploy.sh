#!/bin/sh
# From the Mac: copy the relay (no secrets.env) to HOST:~/smalltv-relay, then install it there.
#   relay/deploy.sh [--system] HOST   HOST: the ssh name of the always-on Linux (systemd) machine
#   DRY_RUN=1 relay/deploy.sh ...     print the commands only, without asking HOST anything (scripts/relay_deploy_selftest.sh)
# Default: install.sh on HOST, the systemd user unit. If HOST has the hardened system unit
# (/etc/systemd/system/smalltv-relay.service, relay/smalltv-relay.hardened.service), or --system is given: the relay's
# code (relay.py, its modules and providers/), the adapters and that unit go to /opt/smalltv-relay and /etc/systemd/system with sudo, the system unit restarts, and
# the user unit is disabled. /etc/smalltv-relay/secrets.env, drop-ins (smalltv-relay.service.d/) and plugins stay as they are.
set -eu
SYSTEM=
[ "${1:-}" = --system ] && { SYSTEM=1; shift; }
HOST=${1:?usage: relay/deploy.sh [--system] HOST}
DIR=$(cd "$(dirname "$0")" && pwd)
run() { if [ "${DRY_RUN:-}" ]; then echo "$*"; else "$@"; fi; }
UNIT=/etc/systemd/system/smalltv-relay.service
[ "$SYSTEM" ] || [ "${DRY_RUN:-}" ] || ! ssh "$HOST" "test -f $UNIT" || SYSTEM=1
CODE="relay.py model.py plan.py contract.py"
run ssh "$HOST" "mkdir -p smalltv-relay/adapters smalltv-relay/providers"
run scp -q $(for f in $CODE; do echo "$DIR/$f"; done) "$DIR/install.sh" "$DIR/smalltv-relay.service" "$DIR/smalltv-relay.hardened.service" "$DIR/secrets.env.example" "$HOST:smalltv-relay/"
run scp -q "$DIR"/adapters/*.json "$HOST:smalltv-relay/adapters/"
run scp -q "$DIR"/providers/*.py "$HOST:smalltv-relay/providers/"
if [ "$SYSTEM" ]; then
  run ssh "$HOST" "set -e; cd smalltv-relay; sudo test -f /etc/smalltv-relay/secrets.env || { echo 'deploy.sh: /etc/smalltv-relay/secrets.env missing (smalltv-relay.hardened.service)' >&2; exit 1; }; sudo install -d /opt/smalltv-relay/adapters /opt/smalltv-relay/providers; sudo install -m 644 $CODE /opt/smalltv-relay/; sudo install -m 644 providers/*.py /opt/smalltv-relay/providers/; sudo install -m 644 adapters/*.json /opt/smalltv-relay/adapters/; sudo install -m 644 smalltv-relay.hardened.service $UNIT; systemctl --user disable --now smalltv-relay.service 2>/dev/null || true; sudo systemctl daemon-reload; sudo systemctl restart smalltv-relay.service; sleep 1; systemctl is-active smalltv-relay.service"
else
  run ssh "$HOST" "sh smalltv-relay/install.sh"
fi
