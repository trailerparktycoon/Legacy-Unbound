#!/usr/bin/env python3
"""Writes oci-requirements.txt: Oracle's oci package and all it needs, each
at one version with the SHA-256 of its files, for the VM's Python (3.12, as
in Ubuntu 24.04) on arm64 and x86-64. vm_install.sh installs exactly that.

    python server/deploy/oci_requirements.py            # the newest oci
    python server/deploy/oci_requirements.py 2.195.1    # that version

Run it now and then (the list doesn't change by itself), read the diff,
commit it and run deploy_relay.py. Asks PyPI through pip; installs nothing.
"""
import json
import os
import subprocess
import sys
import tempfile

from pip._vendor.packaging.requirements import Requirement
from pip._vendor.packaging.utils import canonicalize_name

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "oci-requirements.txt")
# Ubuntu 24.04 has glibc 2.39; pip takes the wheel for the newest it can use,
# down to 2.17 (manylinux2014).
GLIBC = ["2_%d" % minor for minor in range(39, 16, -1)]


def pip_picks(wanted, arch, tmp):
    """pip's choice for these requirements alone (no dependencies) on such a
    machine: its report's entries."""
    report = os.path.join(tmp, arch + ".json")
    cmd = [sys.executable, "-m", "pip", "install", "-q", "--disable-pip-version-check", "--dry-run", "--no-deps",
           "--ignore-installed", "--only-binary=:all:", "--python-version", "3.12", "--implementation", "cp",
           "--abi", "cp312", "--abi", "abi3", "--abi", "none", "--target", os.path.join(tmp, "x"), "--report", report]
    for g in GLIBC:
        cmd += ["--platform", "manylinux_%s_%s" % (g, arch)]
    subprocess.run(cmd + ["--platform", "manylinux2014_" + arch] + wanted, check=True)
    with open(report, encoding="utf-8") as f:
        return json.load(f)["install"]


def resolve(what, arch, tmp):
    """{name: (version, sha256)} for the VM. The dependencies are followed
    here, since pip would judge "python_version < 3.13" and the like by the
    Python and system this runs on."""
    env = {"python_version": "3.12", "python_full_version": "3.12.3", "implementation_name": "cpython",
           "implementation_version": "3.12.3", "platform_python_implementation": "CPython", "os_name": "posix",
           "sys_platform": "linux", "platform_system": "Linux", "platform_machine": arch}
    need = {}       # name: (its version limits, its extras)

    def add(req):
        limits, extras = need.setdefault(canonicalize_name(req.name), (set(), set()))
        before = len(limits) + len(extras)
        limits.update(str(x) for x in req.specifier)
        extras.update(req.extras)
        return len(limits) + len(extras) > before

    add(Requirement(what))
    while True:
        known = len(need)
        items = pip_picks([n + ",".join(sorted(limits)) for n, (limits, _) in sorted(need.items())], arch, tmp)
        more = False
        for i in items:
            extras = need[canonicalize_name(i["metadata"]["name"])][1]
            for line in i["metadata"].get("requires_dist", []):
                req = Requirement(line)
                if not req.marker or any(req.marker.evaluate(dict(env, extra=x)) for x in {""} | extras):
                    more = add(req) or more
        if not more and len(need) == known:
            return {canonicalize_name(i["metadata"]["name"]):
                    (i["metadata"]["version"], i["download_info"]["archive_info"]["hashes"]["sha256"]) for i in items}


def main():
    what = "oci" + ("==" + sys.argv[1] if len(sys.argv) > 1 else "")
    with tempfile.TemporaryDirectory() as tmp:
        got = [resolve(what, arch, tmp) for arch in ("aarch64", "x86_64")]
    lines = ["# Oracle's oci package and all it needs, for the health check and the alerts on",
             "# the VM (Python 3.12, arm64 and x86-64). Made by oci_requirements.py; installed",
             "# by vm_install.sh, which takes no other version and no other file."]
    for name in sorted(set(got[0]) | set(got[1])):
        found = [g[name] for g in got if name in g]
        if len(found) != 2 or found[0][0] != found[1][0]:
            sys.exit("oci_requirements: %s differs between arm64 and x86-64" % name)
        lines.append(" \\\n    ".join(["%s==%s" % (name, found[0][0])] +
                                      ["--hash=sha256:" + h for h in sorted({f[1] for f in found})]))
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("oci_requirements: %d packages, oci %s" % (len(got[0]), got[0]["oci"][0]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
