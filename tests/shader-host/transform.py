import re, sys, os

def convert(src, stage):
    s = src
    # 1. version: 100 -> 310 es (ES 310 is the minimum glslang accepts for SPIR-V).
    #    The directive must be the first token: glslang rejects an ES #version that
    #    comes after the copyright comment block that every Kodi shader starts with.
    if '#version 100' not in s:
        return None, 'no #version 100'
    s = s.replace('#version 100', '', 1)
    s = '#version 310 es\n' + s
    # 2. qualifiers
    if stage == 'vert':
        s = re.sub(r'\battribute\b', 'in', s)
        s = re.sub(r'\bvarying\b', 'out', s)
    else:
        s = re.sub(r'\bvarying\b', 'in', s)
        # declare an explicit fragment output
        s = re.sub(r'\bgl_FragColor\b', 'fragColor', s)
        if 'out vec4 fragColor' not in s:
            # insert after the last leading #version/#extension line, never after a
            # precision line: those can sit inside an #ifdef block (gles_gainmap.frag)
            lines = s.split('\n')
            idx = 1
            for i, l in enumerate(lines[:12]):
                if re.match(r'^\s*#(version|extension)', l):
                    idx = i + 1
            lines.insert(idx, 'out mediump vec4 fragColor;')
            s = '\n'.join(lines)
        # ES 310 fragment must have a default float precision
        if not re.search(r'precision\s+\w+\s+float\s*;', s):
            s = s.replace('#version 310 es', '#version 310 es\nprecision mediump float;', 1)
    # 3. texture functions
    s = re.sub(r'\btexture2D\s*\(', 'texture(', s)
    s = re.sub(r'\btexture2DProj\s*\(', 'textureProj(', s)
    s = re.sub(r'\btextureCube\s*\(', 'texture(', s)
    return s, None

if __name__ == '__main__':
    path, stage = sys.argv[1], sys.argv[2]
    src = open(path).read()
    out, err = convert(src, stage)
    if err:
        sys.exit(err)
    sys.stdout.write(out)
