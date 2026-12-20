#!/bin/sh
# relay/deploy.sh in dry run: the default installs the user unit through install.sh; --system copies to /opt with
# sudo, restarts the system unit, keeps secrets.env where it is and never enables the user unit. No host is asked.
cd "$(dirname "$0")/.."
f=0
fail() { echo "FAIL: $1"; f=1; }
u=$(DRY_RUN=1 sh relay/deploy.sh box) || fail "default dry run exited $?"
s=$(DRY_RUN=1 sh relay/deploy.sh --system box) || fail "--system dry run exited $?"
echo "$u" | grep -qx 'ssh box sh smalltv-relay/install.sh' || fail "default: no install.sh"
echo "$u" | grep -q 'sudo' && fail "default: uses sudo"
echo "$s" | grep -q 'install.sh"*$' && fail "--system: runs install.sh"
echo "$s" | grep -q 'sudo install -m 644 relay.py model.py plan.py contract.py /opt/smalltv-relay/' || fail "--system: the relay's code not copied to /opt"
echo "$s" | grep -q 'sudo install -m 644 providers/\*.py /opt/smalltv-relay/providers/' || fail "--system: providers not copied to /opt"
echo "$u" | grep '^scp' | grep -q 'providers/__init__.py' || fail "default: providers not copied"
echo "$s" | grep -q 'sudo install -m 644 adapters/\*.json /opt/smalltv-relay/adapters/' || fail "--system: adapters not copied"
echo "$s" | grep -q 'sudo systemctl restart smalltv-relay.service' || fail "--system: system unit not restarted"
echo "$s" | grep -q 'systemctl --user disable --now smalltv-relay.service' || fail "--system: user unit left running"
echo "$s" | grep -q 'systemctl --user enable' && fail "--system: enables the user unit"
echo "$s" | grep -q 'sudo test -f /etc/smalltv-relay/secrets.env' || fail "--system: does not require secrets.env in place"
printf '%s\n%s\n' "$u" "$s" | grep '^scp' | grep -Eq 'secrets\.env( |$)' && fail "secrets.env copied"
[ $f = 0 ] && echo "relay deploy selftest ok"; exit $f
