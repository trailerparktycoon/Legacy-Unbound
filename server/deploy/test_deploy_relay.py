#!/usr/bin/env python3
"""deploy_relay.py's steps against a fake VM: nothing here reaches a
network or a VM.

    python server/deploy/test_deploy_relay.py
"""
import argparse
import io
import os
import sys
import unittest
import unittest.mock
from types import SimpleNamespace
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bastion  # noqa: E402
import deploy_relay as dr  # noqa: E402
import udp_echo  # noqa: E402
import vmenv  # noqa: E402

ADDR = "198.51.100.23"          # the fake VM's address: must never be shown


class FakeVM:
    host = ADDR
    private = None

    def redact(self, text):
        return text.replace(ADDR, "<the VM>")

    def ssh(self, command):
        return ["ssh", "ubuntu@" + ADDR, command]

    def scp(self, files, dest):
        return ["scp"] + list(files) + ["ubuntu@%s:%s" % (ADDR, dest)]


class FakeRemote(dr.Remote):
    """A scripted VM: statuses before the restart, after it, and after a
    rollback; services' states; every command it was asked to run."""

    def __init__(self, before=None, after=None, rolled=None, relay_active=True, timer_active=True,
                 dns_after=None, install_rc=0):
        super().__init__(FakeVM())
        self.before = list(before or [None])
        self.after, self.rolled, self.dns_after = after, rolled, dns_after
        self.relay_active, self.timer_active, self.install_rc = relay_active, timer_active, install_rc
        self.phase = "before"
        self.cmds = []
        self.built = None

    def ssh(self, command, timeout=600):
        self.cmds.append(command)
        if "vm_install.sh" in command:
            self.phase = "after"
            return self.install_rc, "active\n"
        if "gdl-relay.prev" in command:
            self.phase = "rolled"
            return 0, "active\n"
        if command == "systemctl is-active gdl-relay":
            ok = self.relay_active if self.phase != "rolled" else True
            return (0, "active\n") if ok else (3, "failed\n")
        if command == "systemctl is-active gdl-relay-health.timer":
            return (0, "active\n") if self.timer_active else (3, "inactive\n")
        return 0, ""

    def scp(self, files, dest):
        self.cmds.append("scp " + " ".join(os.path.basename(f) for f in files))
        return 0, ""

    def status(self, where):
        if self.phase == "before":
            st = self.before.pop(0) if len(self.before) > 1 else self.before[0]
        elif self.phase == "after":
            st = self.dns_after if (where != "vm" and self.dns_after is not None) else self.after
        else:
            st = self.rolled
        if st is None:
            return None, "gdl-relay: no answer (%s)" % ADDR
        return dict(st), "gdl-relay: up %(up)d s, %(rooms)d rooms, %(players)d players" % st

    def build(self, arch, version, out):
        self.built = (arch, version)
        return 0, ""


def st(rooms=0, players=0, build="old00000", up=100):
    return {"up": up, "rooms": rooms, "players": players, "relayed": 0, "build": build}


def args(**kw):
    ap = argparse.ArgumentParser()
    dr.add_args(ap)
    a = ap.parse_args([])
    for k, v in kw.items():
        setattr(a, k, v)
    return a


class Clock:
    def __init__(self):
        self.t = 0.0
        self.sleeps = []

    def time(self):
        return self.t

    def sleep(self, s):
        self.sleeps.append(s)
        self.t += s


def new_build():
    return dr.build_id(dr.build_version())


class Test(unittest.TestCase):
    def run_quiet(self, f, *a, **kw):
        buf = io.StringIO()
        with redirect_stdout(buf):
            try:
                return f(*a, **kw), buf.getvalue()
            except dr.DeployError as e:
                return e, buf.getvalue()

    def assertNoAddress(self, text):
        self.assertNotIn(ADDR, text)

    def test_status_parse(self):
        self.assertEqual(dr.parse_status("gdl-relay: up 5 s, 2 rooms, 3 players, 9 packets relayed; build "
                                         "0a1b2c3d; answered in 4 ms")["build"], "0a1b2c3d")
        old = dr.parse_status("gdl-relay: up 5 s, 2 rooms, 3 players, 9 packets relayed; answered in 4 ms")
        self.assertEqual((old["rooms"], old["players"], old["build"]), (2, 3, "unknown"))
        self.assertIsNone(dr.parse_status("gdl-relay: no answer"))

    def test_build_id_matches_go(self):
        """The relay's -version (main.go's BuildID) and build_id agree."""
        import shutil
        import subprocess
        import tempfile
        if not shutil.which("go"):
            self.skipTest("no go")
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "gdl-relay" + (".exe" if os.name == "nt" else ""))
            subprocess.run(["go", "build", "-ldflags", "-X main.BuildVersion=srv-0123456789ab", "-o", exe, "."],
                           cwd=dr.SERVER, check=True)
            out = subprocess.run([exe, "-version"], capture_output=True, text=True).stdout
        self.assertEqual(out.strip(), "gdl-relay srv-0123456789ab build %s" % dr.build_id("srv-0123456789ab"))

    def test_refuses_with_players(self):
        r = FakeRemote(before=[st(1, 2)])
        e, out = self.run_quiet(dr.deploy, r, args(), sleep=lambda s: None)
        self.assertIsInstance(e, dr.BusyError)
        self.assertFalse(any("vm_install" in c for c in r.cmds), r.cmds)
        self.assertIsNone(r.built)
        self.assertNoAddress(out + str(e))

    def test_force_now(self):
        want = new_build()
        r = FakeRemote(before=[st(1, 2)], after=st(build=want, up=1))
        rc, out = self.run_quiet(dr.deploy, r, args(force_now=True), sleep=lambda s: None)
        self.assertEqual(rc, 0, out)
        self.assertTrue(any("vm_install" in c for c in r.cmds))
        self.assertIn("--force-now", out)

    def test_wait_empty_then_deploy(self):
        want = new_build()
        c = Clock()
        r = FakeRemote(before=[st(1, 2), st(1, 1), st(0, 0)], after=st(build=want, up=1))
        rc, out = self.run_quiet(dr.deploy, r, args(wait_empty=5), sleep=c.sleep, clock=c.time)
        self.assertEqual(rc, 0, out)
        self.assertEqual(c.sleeps[:2], [dr.POLL_S, dr.POLL_S])

    def test_wait_empty_times_out(self):
        c = Clock()
        r = FakeRemote(before=[st(1, 2)])
        e, out = self.run_quiet(dr.deploy, r, args(wait_empty=2), sleep=c.sleep, clock=c.time)
        self.assertIsInstance(e, dr.BusyError)
        self.assertGreaterEqual(c.t, 120)
        self.assertFalse(any("vm_install" in x for x in r.cmds))

    def test_down_relay_is_empty(self):
        want = new_build()
        r = FakeRemote(before=[None], after=st(build=want, up=1))
        rc, out = self.run_quiet(dr.deploy, r, args(), sleep=lambda s: None)
        self.assertEqual(rc, 0, out)
        self.assertNoAddress(out)

    def test_post_check_fails_rolls_back(self):
        r = FakeRemote(before=[st()], after=st(build="old00000", up=1), rolled=st(build="old00000"))
        e, out = self.run_quiet(dr.deploy, r, args(), sleep=lambda s: None)
        self.assertIsInstance(e, dr.DeployError)
        self.assertIn("previous relay is back", str(e))
        self.assertTrue(any(c == dr.ROLLBACK_CMD for c in r.cmds), r.cmds)
        self.assertIn("not " + new_build(), out)

    def test_service_down_rolls_back(self):
        want = new_build()
        r = FakeRemote(before=[st()], after=st(build=want), rolled=st(), relay_active=False)
        e, out = self.run_quiet(dr.deploy, r, args(), sleep=lambda s: None)
        self.assertIn("previous relay is back", str(e))

    def test_dns_wrong_build_rolls_back(self):
        want = new_build()
        r = FakeRemote(before=[st()], after=st(build=want), dns_after=st(build="other000"), rolled=st())
        e, out = self.run_quiet(dr.deploy, r, args(), sleep=lambda s: None)
        self.assertIn("previous relay is back", str(e))
        self.assertIn("by %s" % dr.DNS_NAME, out)
        # Without the DNS check (a spare VM) the same deploy passes.
        r = FakeRemote(before=[st()], after=st(build=want), dns_after=st(build="other000"), rolled=st())
        rc, out = self.run_quiet(dr.deploy, r, args(no_dns_check=True), sleep=lambda s: None)
        self.assertEqual(rc, 0, out)

    def test_timer_down_fails_check(self):
        r = FakeRemote(after=st(), timer_active=False)
        r.phase = "after"
        checks, out = self.run_quiet(dr.postcheck, r, args(), sleep=lambda s: None)
        self.assertEqual([ok for _, ok, _ in checks], [True, True, True, False])

    def test_no_rollback(self):
        r = FakeRemote(before=[st()], after=st(build="old00000"))
        e, out = self.run_quiet(dr.deploy, r, args(no_rollback=True), sleep=lambda s: None)
        self.assertIn("left as it is", str(e))
        self.assertFalse(any(c == dr.ROLLBACK_CMD for c in r.cmds))

    def test_a_relay_that_does_not_start_rolls_back(self):
        # vm_install.sh stops at the restart, with the new unit in place.
        r = FakeRemote(before=[st()], after=st(), rolled=st(build="old00000"), relay_active=False, install_rc=1)
        e, out = self.run_quiet(dr.deploy, r, args(), sleep=lambda s: None)
        self.assertIsInstance(e, dr.DeployError)
        self.assertIn("previous relay is back", str(e))
        self.assertTrue(any(c == dr.ROLLBACK_CMD for c in r.cmds), r.cmds)
        r = FakeRemote(before=[st()], after=st(), relay_active=False, install_rc=1)
        e, out = self.run_quiet(dr.deploy, r, args(no_rollback=True), sleep=lambda s: None)
        self.assertIn("left as it is", str(e))
        self.assertFalse(any(c == dr.ROLLBACK_CMD for c in r.cmds))

    def test_an_install_that_fails_before_the_restart(self):
        r = FakeRemote(before=[st()], after=st(), install_rc=1)
        e, out = self.run_quiet(dr.deploy, r, args(), sleep=lambda s: None)
        self.assertIn("still up", str(e))
        self.assertFalse(any(c == dr.ROLLBACK_CMD for c in r.cmds))

    def test_check_changes_nothing(self):
        r = FakeRemote(before=[st(2, 5)])
        r.phase = "after"
        r.after = st(2, 5)
        checks, out = self.run_quiet(dr.postcheck, r, args(), sleep=lambda s: None)
        self.assertTrue(all(ok for _, ok, _ in checks), out)
        self.assertEqual(r.cmds, ["systemctl is-active gdl-relay", "systemctl is-active gdl-relay-health.timer"])

    def test_rollback_command(self):
        r = FakeRemote(rolled=st())
        res, out = self.run_quiet(dr.rollback, r, args(), sleep=lambda s: None)
        self.assertIsNone(res, out)
        self.assertIn("gdl-relay.prev", dr.ROLLBACK_CMD)
        self.assertIn("gdl-relay.service.prev", dr.ROLLBACK_CMD)
        self.assertIn("gdl-relay.failed", dr.ROLLBACK_CMD)
        self.assertTrue(dr.ROLLBACK_CMD.startswith("sudo sh -c 'set -e; test -x"))

    def test_inactive_is_not_active(self):
        self.assertFalse(dr.active(0, "inactive\n"))
        self.assertTrue(dr.active(0, "active\n"))
        self.assertFalse(dr.active(3, "active\n"))

    def test_dry_run_reaches_nothing(self):
        class NoNet(dr.DryRemote):
            def build(self, arch, version, out):
                return 0, ""
        r = NoNet(FakeVM())
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = dr.deploy(r, args(dry_run=True), sleep=lambda s: None)
        self.assertEqual(rc, 0)
        self.assertIn("dry run: ssh <the VM> sudo sh /tmp/gdl-deploy/vm_install.sh", buf.getvalue())
        self.assertNoAddress(buf.getvalue())


class Echo(unittest.TestCase):
    """The placeholder echo (udp_echo.py) answers echo_test.py and nothing else."""

    def test_answers_the_test_once_and_no_larger(self):
        ask = b"gdl-echo 3 1766534400.123456"
        reply = udp_echo.answer(ask)
        self.assertEqual(reply, b"gdl-back 3 1766534400.123456")
        self.assertEqual(len(reply), len(ask))
        self.assertIsNone(udp_echo.answer(reply))       # two echoes can't keep a packet going

    def test_ignores_everything_else(self):
        for data in (b"", b"x", b"gdl-echo", b"GDL-ECHO 1", b" gdl-echo 1", b"gdl-back 1", b"\0" * 32,
                     b"gdl-echo " + b"a" * 56, b"gdl-echo " + b"a" * 1200):
            self.assertIsNone(udp_echo.answer(data), data[:20])


class GoVersion(unittest.TestCase):
    """Both deploys warn about a Go that gets no security fixes."""

    def test_warns_only_when_too_old(self):
        with unittest.mock.patch.object(vmenv, "GO_FIXED", {(1, 26): 12, (1, 27): 5}):
            for v in ("go1.26.12", "go1.27.5", "go1.27.9", "go1.28.0", "go1.28rc1", "go2.0.0"):
                self.assertIsNone(vmenv.go_warning(v), v)
            for v in ("go1.25.14", "go1.24", "go1.9.7"):
                self.assertIn("no security fixes any more; build with 1.26", vmenv.go_warning(v), v)
            for v in ("go1.26.11", "go1.27.0", "go1.27rc2"):
                self.assertIn("lacks security fixes", vmenv.go_warning(v), v)
            for v in ("", "devel"):
                self.assertIn("can't tell", vmenv.go_warning(v), v)


class SshRules(unittest.TestCase):
    """bastion.py's TCP 22 rules, against a stand-in for Oracle's client."""

    ANY, VCN = "0.0.0.0/0", bastion.VCN_CIDR

    def rule(self, source, low=None, high=None, protocol="6"):
        ports = SimpleNamespace(min=low, max=high) if low else None
        return SimpleNamespace(protocol=protocol, source=source,
                               tcp_options=SimpleNamespace(destination_port_range=ports) if ports else None)

    def after(self, rules, public):
        """(open to more than the VCN, the sources of TCP 22, all the rules, what it said)."""
        sl = SimpleNamespace(id="sl", display_name="sl", ingress_security_rules=rules)
        models = SimpleNamespace(IngressSecurityRule=SimpleNamespace, TcpOptions=SimpleNamespace,
                                 PortRange=SimpleNamespace, UpdateSecurityListDetails=SimpleNamespace)
        vn = SimpleNamespace(
            get_subnet=lambda i: SimpleNamespace(data=SimpleNamespace(security_list_ids=["sl"])),
            get_security_list=lambda i: SimpleNamespace(data=sl),
            update_security_list=lambda i, d: setattr(sl, "ingress_security_rules", d.ingress_security_rules))
        said = []
        with unittest.mock.patch.object(bastion, "say", said.append):
            wide = bastion.ssh_rules(SimpleNamespace(core=SimpleNamespace(models=models)), {}, vn, "sub", public)
        now = sl.ingress_security_rules
        return wide, sorted(r.source for r in now if bastion.lets_ssh_in(r)), now, " ".join(said)

    def test_setup_leaves_it_as_it_is(self):
        relay = SimpleNamespace(protocol="17", source=self.ANY, tcp_options=None)
        wide, ssh, now, _ = self.after([self.rule(self.VCN, 22, 22), relay], None)
        self.assertEqual((wide, ssh), (False, [self.VCN]))      # closed stays closed
        self.assertIn(relay, now)
        wide, ssh, _, _ = self.after([self.rule(self.ANY, 22, 22)], None)
        self.assertEqual((wide, ssh), (True, sorted([self.ANY, self.VCN])))

    def test_close_and_open(self):
        web = self.rule(self.ANY, 443, 443)
        wide, ssh, now, _ = self.after([self.rule(self.ANY, 22, 22), web], False)
        self.assertEqual((wide, ssh), (False, [self.VCN]))
        self.assertIn(web, now)
        self.assertEqual(self.after([web], True)[:2], (True, sorted([self.ANY, self.VCN])))

    def test_close_warns_of_a_wider_rule(self):
        for other in (self.rule(self.ANY), self.rule(self.ANY, 1, 1024), self.rule(self.ANY, protocol="all")):
            wide, _, now, said = self.after([self.rule(self.ANY, 22, 22), other], False)
            self.assertTrue(wide)
            self.assertIn(other, now)       # not ours to take out
            self.assertIn("WARNING", said)


if __name__ == "__main__":
    unittest.main(verbosity=1)
