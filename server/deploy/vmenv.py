"""The online server's VM as the deploy scripts reach it: its address from
the local env file create_vm.py writes (never the repo), and SSH to it,
straight or through the Oracle Bastion (bastion.py) once the env file names
one. Nothing here prints the address."""
import os
import re
import subprocess
import sys

HOME = os.path.expanduser("~")
DEFAULT_ENV = os.path.join(HOME, ".oci", "gdl-online.env")
DEFAULT_KEY = os.path.join(HOME, ".ssh", "gdl-online")

# Go fixes security holes in its two newest releases only (go.dev/doc/devel/release).
# On 2026-12-23 those are 1.27 and 1.26, here with their newest patch
# releases. Bring this up to date when a new Go comes out (February, August).
GO_FIXED = {(1, 26): 12, (1, 27): 5}


def go_version(folder):
    """The Go that builds folder's module ("go1.27.5"), or "" without one."""
    try:
        r = subprocess.run(["go", "env", "GOVERSION"], cwd=folder, capture_output=True, text=True, timeout=300)
    except (OSError, subprocess.TimeoutExpired):
        return ""
    return r.stdout.strip().split(" ")[0] if r.returncode == 0 else ""


def go_warning(version):
    """What to say about building a server with that Go, or None."""
    m = re.match(r"go(\d+)\.(\d+)(?:\.(\d+))?", version)
    if not m:
        return "can't tell which Go this is (%r); use a current one from go.dev/dl" % version
    release, patch = (int(m.group(1)), int(m.group(2))), int(m.group(3) or 0)
    if release < min(GO_FIXED):
        return "Go %d.%d gets no security fixes any more; build with %d.%d or later (go.dev/dl)" % (
            release + min(GO_FIXED))
    if patch < GO_FIXED.get(release, 0):
        return "%s lacks security fixes that are in go%d.%d.%d; update it (go.dev/dl)" % (
            (version,) + release + (GO_FIXED[release],))
    return None


def add_args(ap):
    ap.add_argument("--env-file", default=DEFAULT_ENV)
    ap.add_argument("--key", default=DEFAULT_KEY)
    ap.add_argument("--user", default="ubuntu")
    ap.add_argument("--direct", action="store_true",
                    help="SSH straight to the public address even when the env file names a bastion")


def read_env(path):
    env = {}
    if os.path.exists(path):
        for line in open(path):
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                k, v = line.split("=", 1)
                env[k.strip()] = v.strip()
    return env


def write_env(path, updates):
    """Sets keys in the env file, keeping the others."""
    env = read_env(path)
    env.update({k: v for k, v in updates.items() if v is not None})
    for k in [k for k, v in updates.items() if v is None]:
        env.pop(k, None)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write("# The online server's VM (server/deploy). Local only: never commit or paste.\n")
        for k in sorted(env):
            f.write("%s=%s\n" % (k, env[k]))


class VM:
    def __init__(self, a):
        self.a = a
        self.env = read_env(a.env_file)
        self.env["_path"] = a.env_file
        self.host = os.environ.get("GDL_ONLINE_HOST") or self.env.get("GDL_ONLINE_HOST")
        if not self.host:
            sys.exit("no address for the VM (GDL_ONLINE_HOST or %s)" % a.env_file)
        self.private = self.env.get("GDL_ONLINE_PRIVATE_IP")
        self.bastion = None if a.direct else self.env.get("GDL_ONLINE_BASTION")
        self._proxy = None

    def opts(self):
        o = ["-i", self.a.key, "-o", "BatchMode=yes", "-o", "LogLevel=ERROR", "-o", "ConnectTimeout=20",
             "-o", "ServerAliveInterval=15"]
        if self.bastion:
            if self._proxy is None:
                import bastion  # needs the oci package
                self._proxy = bastion.proxy_command(self.env, self.a.key)
            # Through the bastion the VM is its private address; its host key
            # is kept under the instance's name, as straight.
            o += ["-o", "ProxyCommand=" + self._proxy, "-o", "HostKeyAlias=" + self.alias(),
                  "-o", "StrictHostKeyChecking=accept-new"]
        else:
            o += ["-o", "StrictHostKeyChecking=accept-new"]
        return o

    def alias(self):
        # A rebuilt VM has a new host key: the alias changes with the instance.
        return "%s-%s" % (self.env.get("GDL_ONLINE_NAME", "gdl-online"),
                          self.env.get("GDL_ONLINE_INSTANCE", "vm")[-10:])

    def target(self):
        if self.bastion:
            return "%s@%s" % (self.a.user, self.private)
        return "%s@%s" % (self.a.user, self.host)

    def ssh(self, command):
        return ["ssh"] + self.opts() + [self.target(), command]

    def scp(self, files, dest):
        return ["scp", "-q"] + self.opts() + list(files) + [self.target() + ":" + dest]

    def redact(self, text):
        """Text from the VM as it may be shown: no address or OCID, and no
        control characters (a terminal would act on them) but line ends and
        tabs."""
        text = re.sub(r"[\x00-\x08\x0b-\x1f\x7f-\x9f]", "?", text)
        for v, name in ((self.host, "<the VM>"), (self.private, "<the VM's private address>")):
            if v:
                text = text.replace(v, name)
        return re.sub(r"ocid1\.[a-z0-9.\-]+", "<an OCID>", text)
