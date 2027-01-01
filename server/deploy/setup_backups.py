#!/usr/bin/env python3
"""A weekly backup of the online server's boot volume, inside Always Free.

    ~/.oci-cli/Scripts/python.exe server/deploy/setup_backups.py [--env-file ~/.oci/gdl-online.env]

Makes (or finds) the user-defined backup policy gdl-online-weekly: an
incremental backup every Sunday at 06:00 UTC, each kept 3 weeks, so at
most 4 exist at once (Always Free allows 5 boot and block volume backups in
all; Oracle's own Bronze policy keeps 12 monthly ones, past that). Then it
assigns the policy to the VM's boot volume (the env file's
GDL_ONLINE_BOOT_VOLUME, which create_vm.py writes), in place of any other.
It refuses when the account already has backups that would take the total
past 5. Prints names and counts only.

The report service's folder (/var/lib/gdl-report: players' private
reports) is on the same boot volume, and a volume backup can't leave a
folder out (a volume of its own would leave Always Free). So reports are
deleted on the VM after 8 days (gdl-report-prune.service's -keep-days),
up to a day later (the prune is daily), and a deleted one is gone from
the last backup KEEP_WEEKS weeks after that: 8 + 1 + 21 = 30 days in all,
as the game and README promise. Restoring a
backup brings old reports back until the next daily prune deletes them.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vmenv  # noqa: E402

try:
    import oci
except ImportError:
    sys.exit("setup_backups: needs the oci package (run it with ~/.oci-cli's Python)")

POLICY = "gdl-online-weekly"
KEEP_WEEKS = 3
FREE_BACKUPS = 5
REPORT_DAYS = 8  # gdl-report-prune.service's -keep-days


def say(msg):
    print("setup_backups: " + msg, flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--env-file", default=vmenv.DEFAULT_ENV)
    a = ap.parse_args()
    env = vmenv.read_env(a.env_file)
    cfg = oci.config.from_file(os.environ.get("OCI_CONFIG_FILE", oci.config.DEFAULT_LOCATION),
                               os.environ.get("OCI_CONFIG_PROFILE", oci.config.DEFAULT_PROFILE))
    comp = os.environ.get("OCI_COMPARTMENT") or cfg["tenancy"]
    block = oci.core.BlockstorageClient(cfg)
    bv_id = env.get("GDL_ONLINE_BOOT_VOLUME")
    if not bv_id and env.get("GDL_ONLINE_INSTANCE"):
        # An env file from before create_vm.py wrote it: from the instance.
        compute = oci.core.ComputeClient(cfg)
        inst = compute.get_instance(env["GDL_ONLINE_INSTANCE"]).data
        atts = compute.list_boot_volume_attachments(inst.availability_domain, comp, instance_id=inst.id).data
        bv_id = atts[0].boot_volume_id if atts else None
        if bv_id:
            vmenv.write_env(a.env_file, {"GDL_ONLINE_BOOT_VOLUME": bv_id})
    if not bv_id:
        sys.exit("setup_backups: no boot volume for the VM in %s" % a.env_file)
    m = oci.core.models

    live = ("AVAILABLE", "CREATING", "REQUEST_RECEIVED")
    others = [b for b in block.list_boot_volume_backups(comp).data if b.lifecycle_state in live]
    others += [b for b in block.list_volume_backups(comp).data if b.lifecycle_state in live]
    mine = [b for b in others if getattr(b, "boot_volume_id", None) == bv_id and b.source_type == "SCHEDULED"]
    if len(others) - len(mine) + KEEP_WEEKS + 1 > FREE_BACKUPS:
        sys.exit("setup_backups: the account has %d other backups; with up to %d of this policy that passes "
                 "Always Free's %d. Nothing changed." % (len(others) - len(mine), KEEP_WEEKS + 1, FREE_BACKUPS))

    pol = next((p for p in oci.pagination.list_call_get_all_results(
        block.list_volume_backup_policies, compartment_id=comp).data if p.display_name == POLICY), None)
    if not pol:
        pol = block.create_volume_backup_policy(m.CreateVolumeBackupPolicyDetails(
            compartment_id=comp, display_name=POLICY, schedules=[m.VolumeBackupSchedule(
                backup_type="INCREMENTAL", period="ONE_WEEK", day_of_week="SUNDAY", hour_of_day=6,
                offset_type="STRUCTURED", time_zone="UTC", retention_seconds=KEEP_WEEKS * 7 * 86400)])).data
        say("made the backup policy %s (weekly, kept %d weeks)" % (POLICY, KEEP_WEEKS))
    else:
        say("the backup policy %s is there" % POLICY)
    cur = block.get_volume_backup_policy_asset_assignment(bv_id).data
    if any(c.policy_id == pol.id for c in cur):
        say("the boot volume has it already")
        return 0
    for c in cur:
        block.delete_volume_backup_policy_assignment(c.id)
        say("took another policy off the boot volume")
    block.create_volume_backup_policy_assignment(m.CreateVolumeBackupPolicyAssignmentDetails(
        asset_id=bv_id, policy_id=pol.id))
    say("assigned %s to the boot volume (%d backups in the account now)" % (POLICY, len(others)))
    say("the backups hold the report service's folder too: a report lasts up to %d days in all"
        % (REPORT_DAYS + 1 + KEEP_WEEKS * 7))
    return 0


if __name__ == "__main__":
    sys.exit(main())
