#!/usr/bin/env python3
"""SSH to the online server's VM through the Oracle Bastion (free), so the
VM needs no SSH port open to the internet.

    python bastion.py --setup        # make the bastion (once), note it in the env file; TCP 22 stays as it is
    python bastion.py --close-ssh    # then: TCP 22 only from inside the VCN (the bastion)
    python bastion.py --open-ssh     # back to TCP 22 from anywhere (if the bastion ever fails)
    python bastion.py --proxy        # (vmenv.py) the ProxyCommand for a session, made when needed

Run it with the OCI CLI's venv Python (~/.oci-cli); vmenv.py does that
itself. The bastion is a port-forwarding one in the VM's subnet: each
session (3 hours at most, reused while it has 15 minutes left) forwards to
the VM's private address, port 22, for the gdl-online key. The bastion,
session and addresses go to the local env file only; nothing is printed.
"""
import argparse
import datetime
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vmenv  # noqa: E402

VENV_PY = os.path.join(vmenv.HOME, ".oci-cli", "Scripts" if os.name == "nt" else "bin",
                       "python.exe" if os.name == "nt" else "python")
SESSION_TTL = 3 * 3600
VCN_CIDR = "%d.%d.0.0/16" % (10, 47)  # create_vm.py's


def say(msg):
    print("bastion: " + msg, file=sys.stderr, flush=True)


def proxy_command(env, key):
    """vmenv.py's hook: the ProxyCommand, from the venv's Python."""
    try:
        import oci  # noqa: F401
    except ImportError:
        r = subprocess.run([VENV_PY, os.path.abspath(__file__), "--proxy", "--env-file", env["_path"],
                            "--key", key], capture_output=True, text=True, timeout=300)
        if r.returncode != 0:
            sys.exit("bastion: no session (%s)" % r.stderr.strip()[-300:])
        return r.stdout.strip()
    return _proxy(env["_path"], key)


def clients():
    import oci
    cfg = oci.config.from_file(os.environ.get("OCI_CONFIG_FILE", oci.config.DEFAULT_LOCATION),
                               os.environ.get("OCI_CONFIG_PROFILE", oci.config.DEFAULT_PROFILE))
    return oci, cfg


def _proxy(env_file, key):
    oci, cfg = clients()
    env = vmenv.read_env(env_file)
    bas = oci.bastion.BastionClient(cfg)
    sid, private = env.get("GDL_ONLINE_BASTION_SESSION"), env["GDL_ONLINE_PRIVATE_IP"]
    ok = False
    if sid:
        try:
            s = bas.get_session(sid).data
            left = s.time_created + datetime.timedelta(seconds=s.session_ttl_in_seconds) - \
                datetime.datetime.now(datetime.timezone.utc)
            ok = (s.lifecycle_state == "ACTIVE" and left.total_seconds() > 900 and
                  s.target_resource_details.target_resource_private_ip_address == private)
        except oci.exceptions.ServiceError:
            ok = False
    if not ok:
        with open(key + ".pub") as f:
            pub = f.read().strip()
        m = oci.bastion.models
        s = bas.create_session(m.CreateSessionDetails(
            bastion_id=env["GDL_ONLINE_BASTION"], display_name="gdl-deploy",
            target_resource_details=m.CreatePortForwardingSessionTargetResourceDetails(
                target_resource_private_ip_address=private, target_resource_port=22),
            key_details=m.PublicKeyDetails(public_key_content=pub), key_type="PUB",
            session_ttl_in_seconds=SESSION_TTL)).data
        for _ in range(60):
            s = bas.get_session(s.id).data
            if s.lifecycle_state == "ACTIVE":
                break
            if s.lifecycle_state in ("FAILED", "DELETED"):
                sys.exit("bastion: the session %s" % s.lifecycle_state.lower())
            time.sleep(5)
        else:
            sys.exit("bastion: the session isn't active after 5 minutes")
        sid = s.id
        vmenv.write_env(env_file, {"GDL_ONLINE_BASTION_SESSION": sid})
        # A new session refuses the key for a little while after it is active.
        time.sleep(45)
    host = "host.bastion.%s.oci.oraclecloud.com" % cfg["region"]
    return ('ssh -i "%s" -o BatchMode=yes -o LogLevel=ERROR -o StrictHostKeyChecking=accept-new '
            '-o ConnectTimeout=20 -W %%h:%%p -p 22 %s@%s' % (key, sid, host))


def instance_of(oci, cfg, env):
    compute = oci.core.ComputeClient(cfg)
    vn = oci.core.VirtualNetworkClient(cfg)
    inst = compute.get_instance(env["GDL_ONLINE_INSTANCE"]).data
    att = compute.list_vnic_attachments(inst.compartment_id, instance_id=inst.id).data[0]
    vnic = vn.get_vnic(att.vnic_id).data
    return inst, vnic, vn


def setup(a):
    oci, cfg = clients()
    env = vmenv.read_env(a.env_file)
    inst, vnic, vn = instance_of(oci, cfg, env)
    comp = inst.compartment_id
    bas = oci.bastion.BastionClient(cfg)
    b = next((x for x in bas.list_bastions(comp, name="gdl-online-bastion").data
              if x.lifecycle_state in ("ACTIVE", "CREATING")), None)
    if not b:
        b = bas.create_bastion(oci.bastion.models.CreateBastionDetails(
            bastion_type="STANDARD", compartment_id=comp, target_subnet_id=vnic.subnet_id, name="gdl-online-bastion",
            client_cidr_block_allow_list=["0.0.0.0/0"], max_session_ttl_in_seconds=SESSION_TTL)).data
        say("making the bastion (free)")
    for _ in range(120):
        b = bas.get_bastion(b.id).data
        if b.lifecycle_state == "ACTIVE":
            break
        time.sleep(10)
    else:
        sys.exit("bastion: not active after 20 minutes")
    vmenv.write_env(a.env_file, {"GDL_ONLINE_BASTION": b.id, "GDL_ONLINE_PRIVATE_IP": vnic.private_ip,
                                 "GDL_ONLINE_NAME": inst.display_name})
    say("the bastion is active; noted in the env file")
    # SSH from the bastion's address inside the subnet must be let in. TCP 22
    # from anywhere stays as it is, open or closed.
    if ssh_rules(oci, cfg, vn, vnic.subnet_id, public=None):
        say("TCP 22 is still open to the internet: once a command through the bastion works "
            "(vm_ssh.py uptime), run --close-ssh")


def lets_ssh_in(rule):
    """Whether an ingress rule covers TCP 22 (its own, a wider range, or all)."""
    if rule.protocol == "all":
        return True
    ports = rule.tcp_options.destination_port_range if rule.tcp_options else None
    return rule.protocol == "6" and (ports is None or ports.min <= 22 <= ports.max)


def ssh_rules(oci, cfg, vn, subnet_id, public):
    """TCP 22 in every security list of the subnet: from inside the VCN (the
    bastion's private endpoint), and from anywhere if public is True, not if
    False, as it is now if None. True when it is open to more than the VCN
    afterwards."""
    m = oci.core.models
    sub = vn.get_subnet(subnet_id).data
    open_wide = False
    for sl_id in sub.security_list_ids:
        sl = vn.get_security_list(sl_id).data
        own = [r for r in sl.ingress_security_rules
               if r.protocol == "6" and r.tcp_options and r.tcp_options.destination_port_range and
               r.tcp_options.destination_port_range.min == 22 and r.tcp_options.destination_port_range.max == 22]
        rules = [r for r in sl.ingress_security_rules if r not in own]
        ssh = lambda src: m.IngressSecurityRule(  # noqa: E731
            protocol="6", source=src, tcp_options=m.TcpOptions(destination_port_range=m.PortRange(min=22, max=22)))
        rules.append(ssh(VCN_CIDR))
        if public:
            rules.append(ssh("0.0.0.0/0"))
        elif public is None:
            rules += [r for r in own if r.source != VCN_CIDR]
        vn.update_security_list(sl.id, m.UpdateSecurityListDetails(ingress_security_rules=rules))
        wide = [r for r in rules if lets_ssh_in(r) and r.source != VCN_CIDR]
        say("%s: TCP 22 from %s" % (sl.display_name, "outside the VCN too" if wide else "the VCN only"))
        if wide and public is False:
            say("WARNING: %s has another rule that lets TCP 22 in from outside; take it out in the console"
                % sl.display_name)
        open_wide = open_wide or bool(wide)
    return open_wide


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--env-file", default=vmenv.DEFAULT_ENV)
    ap.add_argument("--key", default=vmenv.DEFAULT_KEY)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--setup", action="store_true")
    g.add_argument("--close-ssh", action="store_true")
    g.add_argument("--open-ssh", action="store_true")
    g.add_argument("--proxy", action="store_true")
    a = ap.parse_args()
    if a.proxy:
        print(_proxy(a.env_file, a.key))
        return 0
    if a.setup:
        setup(a)
        return 0
    oci, cfg = clients()
    inst, vnic, vn = instance_of(oci, cfg, vmenv.read_env(a.env_file))
    ssh_rules(oci, cfg, vn, vnic.subnet_id, public=bool(a.open_ssh))
    return 0


if __name__ == "__main__":
    sys.exit(main())
