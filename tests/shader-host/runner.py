#!/usr/bin/env python3
"""Host-only shader conversion test (Phase 1, test t_shader_host).

Downloads Kodi's GLES 2.0 shader files at an exact commit, converts GLSL ES 1.00
to ES 3.10, compiles each one to SPIR-V with glslang, checks both SPIR-V flavours,
and optionally feeds the result to opengnm-psbc. Writes results.txt next to this
script.

No console is used. No Kodi source tree is needed. No Kodi file is stored in this
repository.

Exit status: 0 = PASS, 1 = FAIL, 3 = BLOCKED (the back end was skipped or did
not build). run.sh returns 2 when glslangValidator is missing.
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from transform import convert  # noqa: E402

REPO = "xbmc/xbmc"
SHADER_DIR = "system/shaders/GLES/2.0"
API_DIR = "https://api.github.com/repos/%s/contents/%s" % (REPO, SHADER_DIR)
RAW_URL = "https://raw.githubusercontent.com/%s/%%s/%s/%%s" % (REPO, SHADER_DIR)
API_COMMIT = "https://api.github.com/repos/%s/commits/%s" % (REPO, "%s")

# Shaders that cannot compile on any platform other than Android. Kodi registers
# them only for the external-OES texture path, which Orbis does not have.
KNOWN_FAIL = {
    "gles_shader_rgba_oes.frag": "samplerExternalOES (Android external texture)",
    "gles_shader_rgba_bob_oes.frag": "samplerExternalOES (Android external texture)",
}

# The compose matrix mirrors BaseYUV2RGBGLSLShader: base file, then InsertSource
# calls for tonemap, dither uniforms and dither body.
COMPOSE_BASE = "gles_yuv2rgb_basic.frag"
COMPOSE_PARTS = [
    "gles_tonemap.frag",
    "gles_dither_uniforms.frag",
    "gles_dither_body.frag",
]
DEFINE_SETS = [
    ["-DXBMC_YV12"],
    ["-DXBMC_NV12"],
    ["-DXBMC_YV12", "-DKODI_LIMITED_RANGE"],
    ["-DXBMC_NV12", "-DXBMC_DITHER", "-DKODI_TONE_MAPPING_HABLE"],
    ["-DXBMC_NV12", "-DXBMC_DITHER", "-DKODI_TRANSFER_PQ"],
]

# Flavour probes: (file, stage, extra flags, expected exit code).
# The probes show what each flavour accepts:
#   quad   - attributes only, no gl_VertexIndex, no plain uniforms  -> both flavours
#   tri    - gl_VertexIndex, a Vulkan-only built-in                 -> -V only
#   uniform- plain uniforms, which is Kodi's model                  -> -G only
# The expected exit code is part of the check; a wrong result is a failure.
FLAVOUR_DIR = os.path.join(HERE, "spirv-flavour")
FLAVOUR_CASES = [
    ("quad.vert", "vert", ["-V"], 0, "Vulkan SPIR-V, attributes only"),
    ("quad.vert", "vert", ["-G"], 0, "OpenGL SPIR-V, attributes only"),
    ("tri.vert", "vert", ["-V"], 0, "Vulkan SPIR-V, gl_VertexIndex"),
    ("tri.vert", "vert", ["-G"], 1, "OpenGL SPIR-V, gl_VertexIndex"),
    ("tri.frag", "frag", ["-V"], 0, "Vulkan SPIR-V, no uniforms"),
    ("tri.frag", "frag", ["-G"], 0, "OpenGL SPIR-V, no uniforms"),
    ("uniform.vert", "vert", ["-V"], 1, "Vulkan SPIR-V, plain uniforms"),
    ("uniform.vert", "vert", ["-G"], 0, "OpenGL SPIR-V, plain uniforms"),
    ("uniform.frag", "frag", ["-V"], 1, "Vulkan SPIR-V, plain uniforms"),
    ("uniform.frag", "frag", ["-G"], 0, "OpenGL SPIR-V, plain uniforms"),
]

PSBC_FLAG = {"vert": "vertex", "frag": "fragment"}


def http_get(url):
    req = urllib.request.Request(url, headers={"User-Agent": "KodiPS4-t_shader_host"})
    return urllib.request.urlopen(req, timeout=60).read()


def resolve_ref(ref):
    """Return the full 40-character commit SHA for a branch, tag or SHA."""
    if re.fullmatch(r"[0-9a-f]{40}", ref):
        return ref
    data = json.loads(http_get(API_COMMIT % ref).decode())
    return data["sha"]


def commit_date(sha):
    data = json.loads(http_get(API_COMMIT % sha).decode())
    return data["commit"]["committer"]["date"]


def raw_url(sha, name):
    return RAW_URL % (sha, name)


def list_shaders(sha):
    data = json.loads(http_get(API_DIR + "?ref=" + sha).decode())
    return sorted(x["name"] for x in data if x["type"] == "file")


def stage_of(name):
    return "vert" if name.endswith(".vert") else "frag"


def run(cmd):
    p = subprocess.run(cmd, capture_output=True, text=True)
    return p.returncode, (p.stdout or "") + (p.stderr or "")


def first_error(out, needle=None):
    for line in out.splitlines():
        if needle is None:
            if "ERROR" in line or "error" in line:
                return line.strip()
        elif needle.lower() in line.lower():
            return line.strip()
    return out.strip().splitlines()[0][:160] if out.strip() else "(no output)"


class Counters:
    def __init__(self):
        # front end
        self.convert_ok = 0
        self.convert_fail = 0
        self.spv_ok = 0
        self.spv_fail = 0
        self.spv_known_fail = 0
        self.include_only = 0
        # composed video shader
        self.compose_ok = 0
        self.compose_fail = 0
        # SPIR-V flavour probes
        self.flavour_ok = 0
        self.flavour_fail = 0
        # back end
        self.psbc_ok = 0
        self.psbc_fail = 0
        self.psbc_skipped = 0
        self.psbc_flavour = {}


def main():
    glslang = os.environ.get("GLSLAYER", "glslangValidator")
    psbc = os.environ.get("PSBC", "")
    ref = os.environ.get("KODI_REF", "master")
    work = os.environ.get("WORK") or tempfile.mkdtemp(prefix="t_shader_host_")
    src_dir = os.path.join(work, "src")
    out_dir = os.path.join(work, "out")
    os.makedirs(src_dir, exist_ok=True)
    os.makedirs(out_dir, exist_ok=True)

    lines = []

    def log(s=""):
        s = s.replace(work, "<work>")
        print(s)
        lines.append(s)

    c = Counters()
    problems = []

    sha = resolve_ref(ref)
    glslang_version = run([glslang, "--version"])[1].strip().splitlines()
    glslang_version = glslang_version[0] if glslang_version else "unknown"
    psbc_version = "not supplied"
    if psbc:
        if os.path.isfile(psbc) and os.access(psbc, os.X_OK):
            psbc_version = "present: " + psbc.replace(work, "<work>")
        else:
            psbc_version = "MISSING: " + psbc
            problems.append("PSBC was given but is not an executable file: %s" % psbc)

    log("t_shader_host — host-only shader conversion test")
    log("date: %s" % time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()))
    log("kodi repo: %s" % REPO)
    log("kodi ref: %s" % ref)
    log("kodi commit: %s" % sha)
    log("kodi commit date: %s" % commit_date(sha))
    log("glslang: %s" % glslang_version)
    log("opengnm-psbc: %s" % psbc_version)
    log("work dir: %s" % work)
    log("")

    # ---- front end: -G on the whole corpus -----------------------------------
    names = list_shaders(sha)
    log("shader files at %s: %d" % (sha[:12], len(names)))
    log("")
    log("A. OpenGL-flavour SPIR-V (-G) on the Kodi corpus")
    log("%-8s %-40s %s" % ("stage", "file", "result"))
    for name in names:
        raw = http_get(raw_url(sha, name))
        with open(os.path.join(src_dir, name), "wb") as f:
            f.write(raw)
        text = raw.decode("utf-8", "replace")
        stage = stage_of(name)

        if "#version" not in text:
            c.include_only += 1
            log("%-8s %-40s INCLUDE (spliced into another shader)" % ("-", name))
            continue

        out_src, err = convert(text, stage)
        if err:
            c.convert_fail += 1
            log("%-8s %-40s CONVERT_FAIL %s" % (stage, name, err))
            problems.append("%s: transform failed: %s" % (name, err))
            continue
        c.convert_ok += 1

        conv_path = os.path.join(out_dir, name + ".310." + stage)
        with open(conv_path, "w") as f:
            f.write(out_src)
        spv_path = os.path.join(out_dir, name + ".spv")
        rc, out = run([glslang, "-G", "-S", stage, "--auto-map-locations", conv_path, "-o", spv_path])
        if rc != 0:
            if name in KNOWN_FAIL:
                c.spv_known_fail += 1
                log("%-8s %-40s SPV_KNOWN_FAIL %s" % (stage, name, KNOWN_FAIL[name]))
            else:
                c.spv_fail += 1
                log("%-8s %-40s SPV_FAIL %s" % (stage, name, first_error(out, "ERROR")))
                problems.append("%s: unexpected glslang failure" % name)
            continue

        size = os.path.getsize(spv_path)
        c.spv_ok += 1
        log("%-8s %-40s SPV_OK  %6d B" % (stage, name, size))

    # ---- composed video shader ---------------------------------------------
    log("")
    log("B. Composed video shader: %s + %s" % (COMPOSE_BASE, " + ".join(COMPOSE_PARTS)))
    comp_path = os.path.join(out_dir, "composed_yuv2rgb.frag")
    composed = None
    try:
        with open(os.path.join(src_dir, COMPOSE_BASE)) as f:
            base_src, err = convert(f.read(), "frag")
        if err:
            raise RuntimeError("base conversion failed: %s" % err)

        def include_part(part):
            with open(os.path.join(src_dir, part)) as f:
                s = f.read()
            s = re.sub(r"\btexture2D\s*\(", "texture(", s)
            s = re.sub(r"\btextureCube\s*\(", "texture(", s)
            s = re.sub(r"\bgl_FragColor\b", "fragColor", s)
            s = re.sub(r"\bvarying\b", "in", s)
            return s

        src = base_src
        for part in COMPOSE_PARTS:
            frag = include_part(part)
            if part == "gles_dither_body.frag":
                m = re.search(r"\n(\s*)fragColor\s*=", src)
                if not m:
                    raise RuntimeError("no fragColor assignment anchor for %s" % part)
                i = m.start() + 1
            else:
                i = src.find("void main")
                if i < 0:
                    raise RuntimeError("no 'void main' anchor for %s" % part)
            src = src[:i] + frag + "\n" + src[i:]
        composed = src
        with open(comp_path, "w") as f:
            f.write(src)
    except (RuntimeError, OSError) as e:
        c.compose_fail += len(DEFINE_SETS)
        log("COMPOSE_FAIL %s" % e)
        problems.append("compose: %s" % e)

    if composed is not None:
        for defines in DEFINE_SETS:
            spv = os.path.join(out_dir, "composed.spv")
            rc, out = run([glslang, "-G", "-S", "frag", "--auto-map-locations"]
                          + defines + [comp_path, "-o", spv])
            tag = " ".join(defines)
            if rc == 0:
                c.compose_ok += 1
                log("%-56s SPV_OK  %6d B" % (tag, os.path.getsize(spv)))
            else:
                c.compose_fail += 1
                log("%-56s SPV_FAIL %s" % (tag, first_error(out, "ERROR")))
                problems.append("composed shader %s: glslang failure" % tag)

    # ---- SPIR-V flavour probes ---------------------------------------------
    log("")
    log("C. SPIR-V flavour probes (files in tests/shader-host/spirv-flavour/)")
    log("%-14s %-6s %-4s %-26s %s" % ("file", "stage", "flag", "result", "meaning"))
    flavour_spv = []
    for name, stage, flags, want, meaning in FLAVOUR_CASES:
        path = os.path.join(FLAVOUR_DIR, name)
        spv = os.path.join(out_dir, "flavour_" + name + flags[0] + ".spv")
        rc, out = run([glslang, flags[0], "-S", stage, "--auto-map-locations", path, "-o", spv])
        ok = (rc == 0) == (want == 0)
        if ok:
            c.flavour_ok += 1
            detail = "SPV_OK %6d B" % os.path.getsize(spv) if rc == 0 else "SPV_REJECTED as expected"
            if rc == 0:
                flavour_spv.append((name, stage, flags[0], spv))
        else:
            c.flavour_fail += 1
            detail = "UNEXPECTED %s" % first_error(out, "ERROR")
            problems.append("flavour probe %s %s: unexpected result" % (name, flags[0]))
        log("%-14s %-6s %-4s %-26s %s" % (name, stage, flags[0], detail, meaning))

    # ---- back end -----------------------------------------------------------
    log("")
    log("D. opengnm-psbc (-4) on the produced modules")
    modules = []
    for name in names:
        spv = os.path.join(out_dir, name + ".spv")
        if os.path.exists(spv):
            modules.append((name, stage_of(name), "-G", spv))
    if composed is not None:
        modules.append(("composed_yuv2rgb.frag", "frag", "-G",
                        os.path.join(out_dir, "composed.spv")))
    modules += flavour_spv

    if not psbc:
        c.psbc_skipped = len(modules)
        log("SKIPPED: PSBC not set, %d module(s) not converted" % len(modules))
        log("         the PS4 shader path is BLOCKED until a working psbc exists")
    else:
        for name, stage, flavour, spv in modules:
            sb = spv.replace(".spv", ".sb")
            rc, out = run([psbc, "-s", PSBC_FLAG[stage], "-f", spv, "-o", sb, "-4"])
            if rc == 0:
                c.psbc_ok += 1
                c.psbc_flavour.setdefault(flavour, [0, 0])[0] += 1
                log("%-40s %-3s PSBC_OK %6d B" % (name, flavour, os.path.getsize(sb)))
            else:
                c.psbc_fail += 1
                c.psbc_flavour.setdefault(flavour, [0, 0])[1] += 1
                log("%-40s %-3s PSBC_FAIL %s" % (name, flavour, first_error(out)))
                problems.append("psbc failed on %s (%s)" % (name, flavour))

    # ---- verdict ------------------------------------------------------------
    frontend_ok = (c.convert_fail == 0 and c.spv_fail == 0)
    compose_ok = (c.compose_fail == 0 and c.compose_ok == len(DEFINE_SETS))
    flavour_ok = (c.flavour_fail == 0)

    if psbc and c.psbc_fail == 0 and c.psbc_ok > 0:
        backend = "PASS"
    elif psbc:
        backend = "FAIL"
    else:
        backend = "SKIPPED"

    if not frontend_ok or not compose_ok or not flavour_ok or backend == "FAIL":
        status, code = "FAIL", 1
    elif backend == "SKIPPED":
        status, code = "BLOCKED", 3
    else:
        status, code = "PASS", 0

    log("")
    log("summary: files=%d convert_ok=%d convert_fail=%d spv_ok=%d spv_fail=%d known_fail=%d include_only=%d"
        % (len(names), c.convert_ok, c.convert_fail, c.spv_ok, c.spv_fail,
           c.spv_known_fail, c.include_only))
    log("summary: composed_ok=%d composed_fail=%d (of %d define sets)"
        % (c.compose_ok, c.compose_fail, len(DEFINE_SETS)))
    log("summary: flavour_ok=%d flavour_fail=%d" % (c.flavour_ok, c.flavour_fail))
    log("summary: psbc_ok=%d psbc_fail=%d psbc_skipped=%d"
        % (c.psbc_ok, c.psbc_fail, c.psbc_skipped))
    for flavour, (ok, bad) in sorted(c.psbc_flavour.items()):
        log("summary: psbc flavour %-3s ok=%d fail=%d%s"
            % (flavour, ok, bad, "" if bad == 0 else "   <- this flavour is not accepted"))
    if psbc and len(c.psbc_flavour) == 2:
        accepted = sorted(f for f, (ok, bad) in c.psbc_flavour.items() if ok == 0 and bad == 0)
        if accepted:
            log("summary: psbc accepted no module in flavour(s) %s" % " ".join(accepted))
    log("")
    log("stage status:")
    log("  frontend (ES 1.00 -> SPIR-V, -G): %s" % ("PASS" if frontend_ok else "FAIL"))
    log("  composed video shader:            %s" % ("PASS" if compose_ok else "FAIL"))
    log("  SPIR-V flavour probes:            %s" % ("PASS" if flavour_ok else "FAIL"))
    log("  backend (SPIR-V -> PS4):          %s" % backend)
    log("")
    if problems:
        log("problems:")
        for p in problems:
            log("  - %s" % p)
        log("")
    log("RESULT: %s (exit %d)" % (status, code))
    if status == "BLOCKED":
        log("note: no PSBC backend was run, so the complete shader pipeline is NOT proven.")

    with open(os.path.join(HERE, "results.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
    if os.environ.get("KEEP_WORK") != "1":
        shutil.rmtree(work, ignore_errors=True)
    return code


if __name__ == "__main__":
    sys.exit(main())
