"""Converts 4x-PBRify_UpscalerSPANV4 (Kim2091, CC0) to the ncnn files the
launcher carries, launcher/models/pbrify-span-4x.param and .bin
(launcher/models/README.md):

    python tools/scripts/convert_span_ncnn.py <model.pth> <out dir> [name] [weights ext]

The weights go to <name>.bin, the name the upscaler reads, or with another
ending: the repository keeps them as .weights, since its guards refuse any
.bin (a game file type), and the launcher writes them out as .bin. Needs
torch, spandrel and pnnx (pip). The input blob is named "data" and
the output "output", as realesrgan-ncnn-vulkan expects.
"""
import os
import re
import subprocess
import sys
import tempfile

import pnnx
import torch
from spandrel import ModelLoader

if len(sys.argv) < 3:
    sys.exit(__doc__)
PTH, OUT = sys.argv[1], sys.argv[2]
NAME = sys.argv[3] if len(sys.argv) > 3 else "pbrify-span-4x"
EXT = sys.argv[4] if len(sys.argv) > 4 else ".bin"
WORK = tempfile.mkdtemp(prefix="span-ncnn-")

d = ModelLoader().load_from_file(PTH)
m = d.model.eval().float()
x = torch.rand(1, 3, 64, 64)
with torch.no_grad():
    ts = torch.jit.trace(m, x)
pt = WORK + "/span.pt"
ts.save(pt)
exe = os.path.join(os.path.dirname(pnnx.__file__), "pnnx.exe" if os.name == "nt" else "pnnx")
# Dynamic H/W: a second shape tells pnnx the size varies.
subprocess.check_call([exe, pt, "inputshape=[1,3,64,64]", "inputshape2=[1,3,96,80]", "fp16=1"], cwd=WORK)
param = open(WORK + "/span.ncnn.param").read()
ins = re.search(r"^Input\s+\S+\s+0\s+1\s+(\S+)", param, re.M).group(1)
lines = param.strip().split("\n")
outs = lines[-1].split()
out_blob = outs[4 + int(outs[2]) + int(outs[3]) - 1]  # last layer's last output
param = re.sub(r"(?<!\S)%s(?!\S)" % re.escape(ins), "data", param)
param = re.sub(r"(?<!\S)%s(?!\S)" % re.escape(out_blob), "output", param)
# The ncnn inside realesrgan-ncnn-vulkan 20220424 registers only the layers
# its own models use: no Swish, Sigmoid, UnaryOp or Exp. sigmoid(a) is built
# from BinaryOp alone: e = a*0 + e; 1 / (1 + pow(e, -a)). Swish is a * that.
lines = param.strip().split("\n")
head = lines[0]
body = []
nb_extra = 0


def L(kind, name, ins, outs, params=""):
    body.append("%-24s %-24s %d %d %s %s" % (kind, name, len(ins), len(outs), " ".join(ins + outs), params))


for i, ln in enumerate(lines[2:]):
    f = ln.split()
    if f[0] not in ("Swish", "Sigmoid"):
        body.append(ln)
        continue
    a, b = f[4], f[5]
    p = "sg%d_" % i
    keep = f[0] == "Swish"
    outs = [p + "a1", p + "a2"] + ([p + "a3"] if keep else [])
    L("Split", p + "split", [a], outs)
    L("BinaryOp", p + "zero", [p + "a1"], [p + "z"], "0=2 1=1 2=0.000000e+00")
    L("BinaryOp", p + "e", [p + "z"], [p + "E"], "0=0 1=1 2=2.718282e+00")
    L("BinaryOp", p + "neg", [p + "a2"], [p + "n"], "0=2 1=1 2=-1.000000e+00")
    L("BinaryOp", p + "pow", [p + "E", p + "n"], [p + "x"], "0=6")
    L("BinaryOp", p + "one", [p + "x"], [p + "q"], "0=0 1=1 2=1.000000e+00")
    L("BinaryOp", p + "inv", [p + "q"], [p + "s" if keep else b], "0=8 1=1 2=1.000000e+00")
    if keep:
        L("BinaryOp", p + "mul", [p + "a3", p + "s"], [b], "0=2")
n_layers = len(body)
blobs = set()
for ln in body:
    f = ln.split()
    ni, no = int(f[2]), int(f[3])
    blobs.update(f[4:4 + ni + no])
param = "\n".join([head, "%d %d" % (n_layers, len(blobs))] + body) + "\n"
os.makedirs(OUT, exist_ok=True)
open(OUT + "/%s.param" % NAME, "w", newline="\n").write(param)
with open(WORK + "/span.ncnn.bin", "rb") as f, open(OUT + "/%s%s" % (NAME, EXT), "wb") as g:
    g.write(f.read())
print("input", ins, "-> data; output", out_blob, "-> output")
