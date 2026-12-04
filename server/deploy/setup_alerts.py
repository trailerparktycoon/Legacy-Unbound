#!/usr/bin/env python3
"""Oracle Monitoring for the online server: an alarm when the relay is down.

    ~/.oci-cli/Scripts/python.exe server/deploy/setup_alerts.py

Makes (or finds, by name), all inside Always Free:
- the dynamic group gdl-relay-vms (the instances in the compartment) and
  the policy gdl-relay-metrics that lets them post metrics in the
  gdl_relay namespace only, so the VM's health check (relay_health.py)
  posts as itself, with no key on the VM, and publish to the topic
  gdl-relay-alerts only, for the report service's alerts
  (report_notify.py; it gets the topic's OCID from deploy_report.py, so
  it needs no permission to list topics);
- the Notifications topic gdl-relay-alerts, with no subscription: the owner
  adds their own email to it in the console (Developer Services >
  Notifications > gdl-relay-alerts > Create Subscription);
- two alarms to that topic: gdl-relay-down (relay_up below 1 for 5
  minutes: the VM is up and the relay isn't answering) and gdl-relay-silent
  (no relay_up at all for 5 minutes: the VM or its health check is down).
  Each repeats every 4 hours while it lasts and says when it clears.

The health check posts 3 points a minute, about 130,000 a month (Always
Free: 500 million ingested, 1 billion read); alarms cost nothing; the topic
sends at most a mail per alarm state change and repeat (1,000 mails a month
free). Prints names only.
"""
import os
import sys

try:
    import oci
except ImportError:
    sys.exit("setup_alerts: needs the oci package (run it with ~/.oci-cli's Python)")

NS = "gdl_relay"
GROUP, POLICY, TOPIC = "gdl-relay-vms", "gdl-relay-metrics", "gdl-relay-alerts"


def say(msg):
    print("setup_alerts: " + msg, flush=True)


def main():
    cfg = oci.config.from_file(os.environ.get("OCI_CONFIG_FILE", oci.config.DEFAULT_LOCATION),
                               os.environ.get("OCI_CONFIG_PROFILE", oci.config.DEFAULT_PROFILE))
    tenancy = cfg["tenancy"]
    comp = os.environ.get("OCI_COMPARTMENT") or tenancy
    idn = oci.identity.IdentityClient(cfg)

    if not [g for g in idn.list_dynamic_groups(tenancy).data if g.name == GROUP and g.lifecycle_state == "ACTIVE"]:
        idn.create_dynamic_group(oci.identity.models.CreateDynamicGroupDetails(
            compartment_id=tenancy, name=GROUP, description="The online server's VMs (gdl-relay health check)",
            matching_rule="ALL {instance.compartment.id = '%s'}" % comp))
        say("made the dynamic group %s" % GROUP)
    else:
        say("the dynamic group %s is there" % GROUP)
    stmts = ["Allow dynamic-group %s to use metrics in tenancy where target.metrics.namespace='%s'" % (GROUP, NS),
             # Publishing only (ONS_TOPIC_PUBLISH, not "use", which also
             # manages subscriptions). Notifications has no topic variable for
             # a where-clause (only the general ones), so the first version's
             # "target.topic.name" never matched and every publish was refused
             # (404 NotAuthorizedOrNotFound). The compartment holds this one
             # topic; a new topic there would be publishable too.
             "Allow dynamic-group %s to {ONS_TOPIC_PUBLISH} in %s" % (
                 GROUP, "tenancy" if comp == tenancy else "compartment id " + comp)]
    pol = [p for p in idn.list_policies(tenancy).data if p.name == POLICY and p.lifecycle_state == "ACTIVE"]
    if not pol:
        idn.create_policy(oci.identity.models.CreatePolicyDetails(
            compartment_id=tenancy, name=POLICY, statements=stmts,
            description="The online server's VMs post their health metrics and alerts"))
        say("made the policy %s" % POLICY)
    elif pol[0].statements != stmts:
        idn.update_policy(pol[0].id, oci.identity.models.UpdatePolicyDetails(statements=stmts))
        say("updated the policy %s" % POLICY)
    else:
        say("the policy %s is there" % POLICY)

    ons = oci.ons.NotificationControlPlaneClient(cfg)
    topic = next((t for t in ons.list_topics(comp, name=TOPIC).data if t.lifecycle_state in ("ACTIVE", "CREATING")),
                 None)
    if not topic:
        topic = ons.create_topic(oci.ons.models.CreateTopicDetails(
            name=TOPIC, compartment_id=comp, description="gdl-relay is down (Monitoring alarms)")).data
        say("made the topic %s (no subscriptions: add your email in the console)" % TOPIC)
    else:
        say("the topic %s is there" % TOPIC)
    subs = ons_subs(cfg, comp, topic.topic_id)
    say("the topic has %d subscription(s)" % subs)

    mon = oci.monitoring.MonitoringClient(cfg)
    have = {a.display_name: a for a in mon.list_alarms(comp).data if a.lifecycle_state == "ACTIVE"}
    alarms = [
        ("gdl-relay-down", "relay_up[1m]{vm = \"gdl-online\"}.max() < 1",
         "gdl-relay on the Oracle VM has not answered its health check for 5 minutes "
         "(the check restarts it after 3 misses). ssh in through the bastion and see "
         "journalctl -u gdl-relay -u gdl-relay-health."),
        ("gdl-relay-silent", "relay_up[1m]{vm = \"gdl-online\"}.absent()",
         "The Oracle VM has posted no relay_up for 5 minutes: the VM, its network or its "
         "health check is down. Check the instance in the console."),
    ]
    for name, query, body in alarms:
        d = dict(display_name=name, compartment_id=comp, metric_compartment_id=comp, namespace=NS, query=query,
                 severity="CRITICAL", body=body, destinations=[topic.topic_id], is_enabled=True,
                 pending_duration="PT5M", repeat_notification_duration="PT4H", is_notifications_per_metric_dimension_enabled=False,
                 message_format="ONS_OPTIMIZED", resolution="1m")
        if name in have:
            mon.update_alarm(have[name].id, oci.monitoring.models.UpdateAlarmDetails(**{
                k: v for k, v in d.items() if k != "compartment_id"}))
            say("updated the alarm %s" % name)
        else:
            mon.create_alarm(oci.monitoring.models.CreateAlarmDetails(**d))
            say("made the alarm %s" % name)
    return 0


def ons_subs(cfg, comp, topic_id):
    dp = oci.ons.NotificationDataPlaneClient(cfg)
    return len(dp.list_subscriptions(comp, topic_id=topic_id).data)


if __name__ == "__main__":
    sys.exit(main())
