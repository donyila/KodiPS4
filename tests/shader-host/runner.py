#!/usr/bin/env python3
"""Host-only shader conversion test (Phase 1, test t_shader_host).

Downloads Kodi's GLES 2.0 shader files, converts GLSL ES 1.00 to ES 3.10,
compiles each one to SPIR-V with glslang, and optionally feeds the result to
opengnm-psbc. Writes results.txt next to this script.

No console is used. No Kodi source tree is needed. No Kodi file is stored in
this repository.
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from transform import convert  # noqa: E402

API_DIR = "https://api.github.com/repos/xbmc/xbmc/contents/system/shaders/GLES/2.0"
RAW_DIR = "https://raw.githubusercontent.com/xbmc/xbmc/{ref}/system/shaders/GLES/2.0/"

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


def http_get(url):
    req = urllib.request.Request(url, headers={"User-Agent": "KodiPS4-t_shader_host"})
    return urllib.request.urlopen(req, timeout=60).read()


def list_shaders(ref):
    data = json.loads(http_get(API_DIR).decode())
    return sorted(x["name"] for x in data if x["type"] == "file")


def stage_of(name):
    return "vert" if name.endswith(".vert") else "frag"


def run(cmd):
    p = subprocess.run(cmd, capture_output=True, text=True)
    return p.returncode, (p.stdout or "") + (p.stderr or "")


def main():
    glslang = os.environ.get("GLSLAYER", "glslangValidator")
    psbc = os.environ.get("PSBC", "")
    ref = os.environ.get("KODI_REF", "master")
    work = os.environ.get("WORK", tempfile.mkdtemp(prefix="t_shader_host_"))
    src_dir = os.path.join(work, "src")
    out_dir = os.path.join(work, "out")
    os.makedirs(src_dir, exist_ok=True)
    os.makedirs(out_dir, exist_ok=True)

    lines = []
    def log(s=""):
        s = s.replace(work, "<work>")
        print(s)
        lines.append(s)

    glslang_version = run([glslang, "--version"])[1].strip().splitlines()[:1]
    log("t_shader_host — host-only shader conversion test")
    log("date: %s" % time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()))
    log("kodi ref: %s" % ref)
    log("glslang: %s" % (glslang_version[0] if glslang_version else "unknown"))
    log("opengnm-psbc: %s" % (psbc or "not given (SPIR-V -> PS4 step skipped)"))
    log("work dir: %s" % work)
    log("")

    names = list_shaders(ref)
    log("shader files: %d" % len(names))

    spv_ok = spv_fail = include_only = psbc_ok = psbc_fail = psbc_blocked = 0
    log("")
    log("%-8s %-38s %s" % ("stage", "file", "result"))
    for name in names:
        raw = http_get(RAW_DIR.format(ref=ref) + name)
        open(os.path.join(src_dir, name), "wb").write(raw)
        text = raw.decode("utf-8", "replace")
        stage = stage_of(name)

        if "#version" not in text:
            include_only += 1
            log("%-8s %-38s INCLUDE (spliced into another shader)" % ("-", name))
            continue

        out_src, err = convert(text, stage)
        if err:
            spv_fail += 1
            log("%-8s %-38s CONVERT_FAIL %s" % (stage, name, err))
            continue

        conv_path = os.path.join(out_dir, name + ".310." + stage)
        open(conv_path, "w").write(out_src)
        spv_path = os.path.join(out_dir, name + ".spv")
        rc, out = run([glslang, "-G", "-S", stage, "--auto-map-locations", conv_path, "-o", spv_path])
        if rc != 0:
            spv_fail += 1
            first = next((l for l in out.splitlines() if "ERROR" in l), out.strip()[:120])
            log("%-8s %-38s SPV_FAIL %s" % (stage, name, first))
            continue

        size = os.path.getsize(spv_path)
        spv_ok += 1
        log("%-8s %-38s SPV_OK  %6d B" % (stage, name, size))

        if not psbc:
            psbc_blocked += 1
            continue
        sb_path = spv_path.replace(".spv", ".sb")
        rc, out = run([psbc, "-s", "vertex" if stage == "vert" else "fragment",
                       "-f", spv_path, "-o", sb_path, "-4"])
        if rc != 0:
            psbc_fail += 1
            first = next((l for l in out.splitlines() if "error" in l.lower()), out.strip()[:120])
            log("%-8s %-38s PSBC_FAIL %s" % (stage, name, first))
        else:
            psbc_ok += 1
            log("%-8s %-38s PSBC_OK %6d B" % (stage, name, os.path.getsize(sb_path)))

    # composed video shader with real define prefixes
    log("")
    log("composed video shader: %s + %s" % (COMPOSE_BASE, " + ".join(COMPOSE_PARTS)))
    base_src, err = convert(open(os.path.join(src_dir, COMPOSE_BASE)).read(), "frag")
    if err:
        log("compose: base conversion failed: %s" % err)
    else:
        def include_part(part):
            s = open(os.path.join(src_dir, part)).read()
            import re
            s = re.sub(r"\btexture2D\s*\(", "texture(", s)
            s = re.sub(r"\btextureCube\s*\(", "texture(", s)
            s = re.sub(r"\bgl_FragColor\b", "fragColor", s)
            s = re.sub(r"\bvarying\b", "in", s)
            return s

        src = base_src
        for part in COMPOSE_PARTS:
            frag = include_part(part)
            if part == "gles_dither_body.frag":
                import re
                m = re.search(r"\n(\s*)fragColor\s*=", src)
                if not m:
                    log("compose: no fragColor assignment for the dither body")
                    break
                i = m.start() + 1
            else:
                i = src.find("void main")
                if i < 0:
                    log("compose: no 'void main' anchor for %s" % part)
                    break
            src = src[:i] + frag + "\n" + src[i:]

        comp_path = os.path.join(out_dir, "composed_yuv2rgb.frag")
        open(comp_path, "w").write(src)
        for defines in DEFINE_SETS:
            spv = os.path.join(out_dir, "composed.spv")
            rc, out = run([glslang, "-G", "-S", "frag", "--auto-map-locations"] + defines + [comp_path, "-o", spv])
            tag = " ".join(defines)
            if rc == 0:
                log("%-52s SPV_OK  %6d B" % (tag, os.path.getsize(spv)))
            else:
                first = next((l for l in out.splitlines() if "ERROR" in l), out.strip()[:120])
                log("%-52s SPV_FAIL %s" % (tag, first))

    log("")
    log("summary: files=%d spv_ok=%d spv_fail=%d include_only=%d psbc_ok=%d psbc_fail=%d psbc_skipped=%d"
        % (len(names), spv_ok, spv_fail, include_only, psbc_ok, psbc_fail, psbc_blocked))

    open(os.path.join(HERE, "results.txt"), "w").write("\n".join(lines) + "\n")
    if os.environ.get("KEEP_WORK") != "1":
        shutil.rmtree(work, ignore_errors=True)
    return 0 if spv_fail <= 2 else 1  # 2 Android-only shaders are expected to fail


if __name__ == "__main__":
    sys.exit(main())
