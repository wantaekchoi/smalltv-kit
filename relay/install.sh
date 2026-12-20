#!/bin/sh
# Runs ON the relay host (Linux with systemd), from the copy deploy.sh made in ~/smalltv-relay: the systemd user unit, started.
# A host with the hardened system unit is updated by deploy.sh itself (deploy.sh --system), not by this script.
# secrets.env is written by hand there (secrets.env.example); without RELAY_TOKEN every request gets 403.
set -eu
cd "$HOME/smalltv-relay"
python3 -c 'import sys; sys.exit(sys.version_info < (3, 9))' || { echo "install.sh: python3 3.9+ needed" >&2; exit 1; }
[ -f secrets.env ] || { cp secrets.env.example secrets.env; chmod 600 secrets.env; echo "install.sh: fill in ~/smalltv-relay/secrets.env, then run again" >&2; exit 1; }
mkdir -p "$HOME/.config/systemd/user"
cp smalltv-relay.service "$HOME/.config/systemd/user/"
systemctl --user daemon-reload
systemctl --user enable --now smalltv-relay.service
systemctl --user restart smalltv-relay.service
loginctl enable-linger "$(id -un)" 2>/dev/null || echo "install.sh: run 'sudo loginctl enable-linger $(id -un)' so it runs without a login" >&2
sleep 1
curl -s -o /dev/null -w "install.sh: relay answers %{http_code} (403 = up, token required)\n" http://127.0.0.1:8090/t || true
