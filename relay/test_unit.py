# cd relay && python3 -m unittest test_unit.py — the hardened unit parses and keeps its promises (systemd-analyze verify when installed).
import pathlib, re, shutil, subprocess, unittest

UNIT = pathlib.Path(__file__).with_name("smalltv-relay.hardened.service")


def parse():
    out, sec = {}, None
    for line in UNIT.read_text().splitlines():
        if not line.strip() or line.startswith(("#", ";")):
            continue
        m = re.fullmatch(r"\[(\w+)\]", line.strip())
        if m:
            sec = m.group(1)
            continue
        k, eq, v = line.partition("=")
        assert eq and sec, "not a unit line: " + line
        out.setdefault((sec, k), []).append(v)
    return out


class Unit(unittest.TestCase):
    def test_lan_only(self):
        u = parse()
        allow = " ".join(u[("Service", "IPAddressAllow")]).split()
        self.assertEqual(allow[0], "localhost")
        self.assertEqual(set(allow[1:]), {"192.168.0.0/16", "10.0.0.0/8", "172.16.0.0/12"})
        deny = " ".join(u[("Service", "IPAddressDeny")]).split()
        self.assertTrue({"192.168.0.0/16", "10.0.0.0/8", "172.16.0.0/12", "169.254.0.0/16"} <= set(deny))
        self.assertNotIn("any", deny)   # the upstream APIs are public addresses

    def test_listen_address_is_configurable(self):
        u = parse()
        self.assertIn("RELAY_HOST=0.0.0.0", u[("Service", "Environment")])
        self.assertIn("-/etc/smalltv-relay/relay.env", u[("Service", "EnvironmentFile")])
        self.assertIn("--host ${RELAY_HOST}", u[("Service", "ExecStart")][0])
        self.assertNotIn("127.0.0.1", u[("Service", "ExecStart")][0])

    def test_hardening_kept(self):
        u = parse()
        for k in ("DynamicUser=yes", "ProtectSystem=strict", "ProtectHome=yes", "NoNewPrivileges=yes", "PrivateDevices=yes",
                  "MemoryDenyWriteExecute=yes", "RestrictAddressFamilies=AF_INET AF_INET6 AF_UNIX", "CapabilityBoundingSet="):
            key, _, val = k.partition("=")
            self.assertIn(val, u[("Service", key)], k)

    def test_a_private_file_reaches_the_relay_by_credential(self):
        # Why the area file is not "root-owned 600 under /opt/smalltv-relay": the service is a throwaway user with no
        # capabilities (so no CAP_DAC_OVERRIDE), it cannot open another user's 0600 file. LoadCredential= reads it as
        # root and hands the service a copy in $CREDENTIALS_DIRECTORY, which is how secrets.env arrives.
        u = parse()
        self.assertIn("yes", u[("Service", "DynamicUser")])
        self.assertEqual(u[("Service", "CapabilityBoundingSet")], [""])
        self.assertIn("secrets.env:/etc/smalltv-relay/secrets.env", u[("Service", "LoadCredential")])
        self.assertIn("strict", u[("Service", "ProtectSystem")])   # /opt is readable, not writable: no state there

    @unittest.skipUnless(shutil.which("systemd-analyze"), "systemd-analyze not installed")
    def test_systemd_verify(self):
        r = subprocess.run(["systemd-analyze", "verify", str(UNIT)], capture_output=True, text=True)
        self.assertNotIn("smalltv-relay.hardened.service:", r.stderr)


if __name__ == "__main__":
    unittest.main()
