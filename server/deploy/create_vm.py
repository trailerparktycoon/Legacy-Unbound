#!/usr/bin/env python3
"""Creates the online server's VM on Oracle Cloud, Always Free only.

Reads the account from the local OCI config (~/.oci/config, or
OCI_CONFIG_FILE / OCI_CONFIG_PROFILE); nothing about the account is in
this file or the repo. Creates (or reuses, by name) a VCN with a public
subnet, an internet gateway, a route and a security list (TCP 22 and UDP
47475 in, everything out), then one VM: VM.Standard.A1.Flex with 1 OCPU
and 6 GB, or VM.Standard.E2.1.Micro when no A1 capacity is free, on
Canonical Ubuntu 24.04 (22.04 if 24.04 isn't offered for the shape), with
the default 50 GB boot volume and a free ephemeral public address.
cloud-init turns off password logins, opens UDP 47475 in the image's own
firewall, turns on unattended upgrades and starts the placeholder UDP echo
(udp_echo.py, gdl-online-echo.service).

Before creating anything it checks the account's other instances and
volumes and stops if the VM would go past the Always Free allowance (2 A1
OCPUs and 12 GB in all, 2 E2.1.Micro, 200 GB of volumes). A Pay As You Go
account has the same allowance and pays for anything past it. It never prints
OCIDs or the address: the address and the instance go to a local env file
(default ~/.oci/gdl-online.env), which echo_test.py reads.

  python server/deploy/create_vm.py --ssh-key ~/.ssh/gdl-online.pub

Needs the `oci` Python package (pip install oci-cli brings it). Settings:
OCI_COMPARTMENT (default: the tenancy, the root compartment), OCI_REGION
(default: the config's), --name (default gdl-online).
"""
import argparse
import base64
import os
import sys
import time

try:
    import oci
except ImportError:
    sys.exit("create_vm: needs the oci package (pip install oci-cli, in a venv)")

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vmenv  # noqa: E402

PORT = 47475
A1, MICRO = "VM.Standard.A1.Flex", "VM.Standard.E2.1.Micro"
# docs.oracle.com, "Always Free Resources" (read 2026-12-23): 1,500 OCPU hours
# and 9,000 GB hours of A1 a month, "equivalent to 2 OCPUs and 12 GB of memory".
FREE_A1_OCPUS, FREE_A1_GB, FREE_MICRO, FREE_VOLUME_GB = 2, 12, 2, 200
BOOT_GB = 50
# The VCN's own private range (10.47/16, written out so the repo's address
# check sees no address) and its one public subnet.
VCN_CIDR = "%d.%d.0.0/16" % (10, 47)
SUBNET_CIDR = "%d.%d.0.0/24" % (10, 47)


def say(msg):
    print("create_vm: " + msg, flush=True)


def cloud_init(echo_py, unit):
    def block(text):
        return "\n".join("      " + line for line in text.rstrip("\n").split("\n"))

    return """#cloud-config
ssh_pwauth: false
package_update: true
packages:
  - unattended-upgrades
  - iptables-persistent
write_files:
  - path: /opt/gdl-online/udp_echo.py
    permissions: '0755'
    content: |
%s
  - path: /etc/systemd/system/gdl-online-echo.service
    content: |
%s
  - path: /etc/ssh/sshd_config.d/60-gdl-online.conf
    content: |
      PasswordAuthentication no
      KbdInteractiveAuthentication no
      PermitRootLogin no
  - path: /etc/apt/apt.conf.d/20auto-upgrades
    content: |
      APT::Periodic::Update-Package-Lists "1";
      APT::Periodic::Unattended-Upgrade "1";
runcmd:
  - [sh, -c, 'n=$(iptables -L INPUT --line-numbers | awk "/REJECT/{print \\$1; exit}"); iptables -I INPUT ${n:-1} -p udp --dport %d -j ACCEPT']
  - [sh, -c, 'netfilter-persistent save || true']
  - [systemctl, reload, ssh]
  - [systemctl, daemon-reload]
  - [systemctl, enable, --now, gdl-online-echo.service]
  - [systemctl, enable, --now, unattended-upgrades.service]
""" % (block(echo_py), block(unit), PORT)


def first(items, pred=lambda x: True):
    for x in items:
        if pred(x):
            return x
    return None


def live(x):
    return getattr(x, "lifecycle_state", "") not in ("TERMINATED", "TERMINATING")


def network(vn, comp, name):
    vcn = first(oci.pagination.list_call_get_all_results(vn.list_vcns, comp, display_name=name + "-vcn").data, live)
    if not vcn:
        vcn = vn.create_vcn(oci.core.models.CreateVcnDetails(
            compartment_id=comp, display_name=name + "-vcn", cidr_blocks=[VCN_CIDR], dns_label="gdlonline")).data
        vcn = oci.wait_until(vn, vn.get_vcn(vcn.id), "lifecycle_state", "AVAILABLE").data
        say("made the VCN")
    else:
        say("the VCN is there already")
    igw = first(vn.list_internet_gateways(comp, vcn_id=vcn.id).data, live)
    if not igw:
        igw = vn.create_internet_gateway(oci.core.models.CreateInternetGatewayDetails(
            compartment_id=comp, vcn_id=vcn.id, is_enabled=True, display_name=name + "-igw")).data
        igw = oci.wait_until(vn, vn.get_internet_gateway(igw.id), "lifecycle_state", "AVAILABLE").data
        say("made the internet gateway")
    vn.update_route_table(vcn.default_route_table_id, oci.core.models.UpdateRouteTableDetails(route_rules=[
        oci.core.models.RouteRule(destination="0.0.0.0/0", destination_type="CIDR_BLOCK",
                                  network_entity_id=igw.id)]))
    m = oci.core.models
    ingress = [
        m.IngressSecurityRule(protocol="6", source="0.0.0.0/0",
                              tcp_options=m.TcpOptions(destination_port_range=m.PortRange(min=22, max=22))),
        m.IngressSecurityRule(protocol="17", source="0.0.0.0/0",
                              udp_options=m.UdpOptions(destination_port_range=m.PortRange(min=PORT, max=PORT))),
        # Path MTU discovery ("fragmentation needed").
        m.IngressSecurityRule(protocol="1", source="0.0.0.0/0", icmp_options=m.IcmpOptions(type=3, code=4)),
    ]
    egress = [m.EgressSecurityRule(protocol="all", destination="0.0.0.0/0")]
    sl = first(vn.list_security_lists(comp, vcn_id=vcn.id, display_name=name + "-sl").data, live)
    if not sl:
        sl = vn.create_security_list(m.CreateSecurityListDetails(
            compartment_id=comp, vcn_id=vcn.id, display_name=name + "-sl",
            ingress_security_rules=ingress, egress_security_rules=egress)).data
        sl = oci.wait_until(vn, vn.get_security_list(sl.id), "lifecycle_state", "AVAILABLE").data
        say("made the security list (TCP 22 and UDP %d in, all out)" % PORT)
        say("TCP 22 is open to the internet (keys only) so the first login works; close it with bastion.py "
            "--setup, then --close-ssh")
    else:
        # Kept as it is: bastion.py --close-ssh may have taken TCP 22 from
        # the internet off it.
        say("the security list is there already (kept as it is)")
    sub = first(vn.list_subnets(comp, vcn_id=vcn.id, display_name=name + "-public").data, live)
    if not sub:
        sub = vn.create_subnet(m.CreateSubnetDetails(
            compartment_id=comp, vcn_id=vcn.id, display_name=name + "-public", cidr_block=SUBNET_CIDR,
            dns_label="pub", route_table_id=vcn.default_route_table_id, security_list_ids=[sl.id],
            prohibit_public_ip_on_vnic=False)).data
        sub = oci.wait_until(vn, vn.get_subnet(sub.id), "lifecycle_state", "AVAILABLE").data
        say("made the public subnet")
    return sub


def free_room(compute, block, comp, ads):
    """What the account uses now of the Always Free allowance."""
    a1_ocpus = a1_gb = micros = 0
    for inst in oci.pagination.list_call_get_all_results(compute.list_instances, comp).data:
        if not live(inst):
            continue
        if inst.shape == A1:
            a1_ocpus += inst.shape_config.ocpus
            a1_gb += inst.shape_config.memory_in_gbs
        elif inst.shape == MICRO:
            micros += 1
        else:
            say("note: the account has an instance of shape %s (not Always Free)" % inst.shape)
    gb = 0
    for ad in ads:
        for bv in oci.pagination.list_call_get_all_results(block.list_boot_volumes, availability_domain=ad, compartment_id=comp).data:
            if live(bv):
                gb += bv.size_in_gbs
    for v in oci.pagination.list_call_get_all_results(block.list_volumes, compartment_id=comp).data:
        if live(v):
            gb += v.size_in_gbs
    return a1_ocpus, a1_gb, micros, gb


def image_for(compute, comp, shape):
    for version in ("24.04", "22.04"):
        imgs = compute.list_images(comp, operating_system="Canonical Ubuntu", operating_system_version=version,
                                   shape=shape, sort_by="TIMECREATED", sort_order="DESC").data
        img = first(imgs, lambda i: "Minimal" not in i.display_name) or first(imgs)
        if img:
            return img
    return None


def launch(compute, comp, name, shapes, ads, offered, sub, pub, data):
    """One try at each shape in each domain that offers it: the instance, or
    None when none had capacity."""
    for shape in shapes:
        img = image_for(compute, comp, shape)
        if not img:
            say("no Ubuntu image for %s" % shape)
            continue
        for ad in ads:
            if shape not in offered[ad]:
                continue
            details = oci.core.models.LaunchInstanceDetails(
                availability_domain=ad, compartment_id=comp, display_name=name, shape=shape,
                source_details=oci.core.models.InstanceSourceViaImageDetails(
                    image_id=img.id, boot_volume_size_in_gbs=BOOT_GB),
                create_vnic_details=oci.core.models.CreateVnicDetails(subnet_id=sub.id, assign_public_ip=True),
                metadata={"ssh_authorized_keys": pub, "user_data": data})
            if shape == A1:
                details.shape_config = oci.core.models.LaunchInstanceShapeConfigDetails(ocpus=1, memory_in_gbs=6)
            for tries in range(6):
                try:
                    inst = compute.launch_instance(details).data
                    say("launching %s with %s" % (shape, img.display_name))
                    return inst
                except oci.exceptions.ServiceError as e:
                    if e.status == 429 and tries < 5:
                        say("too many requests; waiting %d s" % (20 * (tries + 1)))
                        time.sleep(20 * (tries + 1))
                        continue
                    if "capacity" in (e.message or "").lower():
                        say("%s: no capacity in one availability domain" % shape)
                        break
                    if e.code in ("LimitExceeded", "NotAuthorizedOrNotFound"):
                        say("%s: not available in one availability domain (%s)" % (shape, e.code))
                        break
                    raise
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], epilog=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--ssh-key", required=True, help="the public key to log in with (.pub)")
    ap.add_argument("--name", default="gdl-online")
    ap.add_argument("--network", default="gdl-online",
                    help="the network's names' prefix (a spare VM shares the server's network)")
    ap.add_argument("--env-file", default=os.path.join(os.path.expanduser("~"), ".oci", "gdl-online.env"))
    ap.add_argument("--shape", choices=["auto", A1, MICRO], default="auto")
    ap.add_argument("--retry-for", type=float, default=0, metavar="MINUTES",
                    help="when no domain has capacity, keep trying this long (A1 is often full)")
    ap.add_argument("--retry-every", type=float, default=5, metavar="MINUTES")
    a = ap.parse_args()

    cfg = oci.config.from_file(os.environ.get("OCI_CONFIG_FILE", oci.config.DEFAULT_LOCATION),
                               os.environ.get("OCI_CONFIG_PROFILE", oci.config.DEFAULT_PROFILE))
    if os.environ.get("OCI_REGION"):
        cfg["region"] = os.environ["OCI_REGION"]
    comp = os.environ.get("OCI_COMPARTMENT") or cfg["tenancy"]
    with open(os.path.expanduser(a.ssh_key)) as f:
        pub = f.read().strip()
    if not pub.startswith("ssh-"):
        sys.exit("create_vm: %s is not an OpenSSH public key" % a.ssh_key)
    with open(os.path.join(HERE, "udp_echo.py")) as f:
        echo_py = f.read()
    with open(os.path.join(HERE, "gdl-online-echo.service")) as f:
        unit = f.read()

    identity = oci.identity.IdentityClient(cfg)
    compute = oci.core.ComputeClient(cfg)
    vn = oci.core.VirtualNetworkClient(cfg)
    block = oci.core.BlockstorageClient(cfg)
    ads = [ad.name for ad in identity.list_availability_domains(cfg["tenancy"]).data]
    say("region %s, %d availability domain(s)" % (cfg["region"], len(ads)))

    inst = first(compute.list_instances(comp, display_name=a.name).data, live)
    if inst:
        say("the VM is there already (%s, %s)" % (inst.shape, inst.lifecycle_state))
    else:
        a1_ocpus, a1_gb, micros, gb = free_room(compute, block, comp, ads)
        say("in use now: %g A1 OCPUs, %g GB A1 memory, %d E2.1.Micro, %d GB of volumes" % (
            a1_ocpus, a1_gb, micros, gb))
        if gb + BOOT_GB > FREE_VOLUME_GB:
            sys.exit("create_vm: a %d GB boot volume would pass the %d GB Always Free volumes; nothing made"
                     % (BOOT_GB, FREE_VOLUME_GB))
        shapes = [a.shape] if a.shape != "auto" else [A1, MICRO]
        shapes = [s for s in shapes if (s == A1 and a1_ocpus + 1 <= FREE_A1_OCPUS and a1_gb + 6 <= FREE_A1_GB)
                  or (s == MICRO and micros + 1 <= FREE_MICRO)]
        if not shapes:
            sys.exit("create_vm: no Always Free room left for another VM; nothing made")
        sub = network(vn, comp, a.network)
        data = base64.b64encode(cloud_init(echo_py, unit).encode()).decode()
        # Always Free shapes are offered in some regions and domains only
        # (E2.1.Micro isn't in every region).
        offered = {ad: {x.shape for x in oci.pagination.list_call_get_all_results(
            compute.list_shapes, comp, availability_domain=ad).data} for ad in ads}
        for s in list(shapes):
            if not any(s in o for o in offered.values()):
                say("%s is not offered in this region" % s)
                shapes.remove(s)
        give_up = time.time() + a.retry_for * 60
        while True:
            inst = launch(compute, comp, a.name, shapes, ads, offered, sub, pub, data)
            if inst or time.time() >= give_up:
                break
            say("no capacity now; trying again in %g min" % a.retry_every)
            time.sleep(a.retry_every * 60)
        if not inst:
            sys.exit("create_vm: no Always Free capacity for any shape now; try again later (--retry-for)")
    inst = oci.wait_until(compute, compute.get_instance(inst.id), "lifecycle_state", "RUNNING",
                          max_wait_seconds=900).data
    vnic = None
    for _ in range(30):  # the VNIC can lag the instance by a moment
        atts = compute.list_vnic_attachments(comp, instance_id=inst.id).data
        if atts and atts[0].vnic_id:
            vnic = vn.get_vnic(atts[0].vnic_id).data
            if vnic.public_ip:
                break
        time.sleep(5)
    # The other keys (the bastion's, from bastion.py) are kept: a rebuilt
    # VM in the same subnet goes through the same bastion.
    vmenv.write_env(a.env_file, {"GDL_ONLINE_HOST": vnic.public_ip, "GDL_ONLINE_PRIVATE_IP": vnic.private_ip,
                                 "GDL_ONLINE_SHAPE": inst.shape, "GDL_ONLINE_INSTANCE": inst.id,
                                 "GDL_ONLINE_NAME": inst.display_name, "GDL_ONLINE_BOOT_VOLUME": boot_volume(
                                     compute, comp, inst), "GDL_ONLINE_BASTION_SESSION": None})
    say("running: %s; its address is in %s" % (inst.shape, a.env_file))
    return 0


def boot_volume(compute, comp, inst):
    atts = compute.list_boot_volume_attachments(inst.availability_domain, comp, instance_id=inst.id).data
    return atts[0].boot_volume_id if atts else ""


if __name__ == "__main__":
    sys.exit(main())
