"""GLSL ES 1.00 -> GLSL ES 3.10 source transform for Kodi's GLES 2.0 shaders.

Only code is rewritten. Comments and preprocessor directive lines are kept byte for
byte (except the `#version` line, which must move to line 1 because glslang rejects
an ES `#version` that comes after the licence comment block).

Run `test_transform.py` to check the rules.
"""

import re
import sys

# The directives glslang allows before the first code statement. The injected
# fragment output declaration is placed after them.
_LEADING = re.compile(r'^\s*#(version|extension)\b')


def _mask(src):
    """Return (code, masks) where every comment and every preprocessor line of
    `code` is replaced by spaces of the same length, so that a regex can never
    change text inside a comment or a directive. Line structure is preserved so
    that offsets and line numbers stay valid."""
    out = list(src)
    n = len(src)
    i = 0
    at_line_start = True
    while i < n:
        c = src[i]
        if at_line_start:
            j = i
            while j < n and src[j] in ' \t':
                j += 1
            if j < n and src[j] == '#':
                # whole directive, including a trailing backslash continuation
                k = j
                while True:
                    e = src.find('\n', k)
                    if e < 0:
                        e = n
                        break
                    if src[e - 1:e] == '\\' or (e >= 2 and src[e - 2:e] == '\\\r'):
                        k = e + 1
                        continue
                    break
                for p in range(j, e):
                    if out[p] != '\n':
                        out[p] = ' '
                i = e
                at_line_start = True
                continue
            at_line_start = False
        if c == '/' and src[i:i + 2] == '//':
            e = src.find('\n', i)
            if e < 0:
                e = n
            for p in range(i, e):
                out[p] = ' '
            i = e
            continue
        if c == '/' and src[i:i + 2] == '/*':
            e = src.find('*/', i + 2)
            e = n if e < 0 else e + 2
            for p in range(i, e):
                if out[p] != '\n':
                    out[p] = ' '
            i = e
            continue
        if c == '\n':
            at_line_start = True
        elif c not in ' \t\r':
            at_line_start = False
        i += 1
    return ''.join(out)


def _apply(src, edits):
    """Apply [(start, end, text)] edits to `src`, right to left."""
    for start, end, text in sorted(edits, key=lambda e: e[0], reverse=True):
        src = src[:start] + text + src[end:]
    return src


def _top_level(src):
    """Drop every line inside #if/#ifdef/#ifndef ... #endif, keeping only code that
    is always active. Used to decide whether a default precision really exists."""
    out = []
    depth = 0
    for line in src.split('\n'):
        stripped = line.strip()
        if stripped.startswith('#'):
            word = stripped.split()[0] if stripped.split() else '#'
            if word in ('#if', '#ifdef', '#ifndef'):
                depth += 1
                out.append('')
                continue
            if word == '#endif':
                depth = max(0, depth - 1)
                out.append('')
                continue
        out.append(line if depth == 0 else '')
    return '\n'.join(out)


def _sub(masked, pattern, repl):
    """Return edits for every match of `pattern` in the masked code."""
    return [(m.start(), m.end(), repl) for m in re.finditer(pattern, masked)]


def _unmask_guard(name):
    # a match is in code only if it contains no space that replaces masked text
    return name


def convert(src, stage):
    """Return (converted_source, error). `stage` is 'vert' or 'frag'."""
    if '#version 100' not in src:
        return None, 'no #version 100'
    if stage not in ('vert', 'frag'):
        return None, 'unknown stage %r' % stage

    # 1. version: 100 -> 310 es (the minimum glslang accepts for SPIR-V). The
    #    directive must be the first token, so it moves above the licence block.
    s = src.replace('#version 100', '', 1)
    s = '#version 310 es\n' + s

    # 2. rewrite code only; comments and directives are masked out
    masked = _mask(s)
    edits = []
    if stage == 'vert':
        edits += _sub(masked, r'\battribute\b', 'in')
        edits += _sub(masked, r'\bvarying\b', 'out')
    else:
        edits += _sub(masked, r'\bvarying\b', 'in')
        edits += _sub(masked, r'\bgl_FragColor\b', 'fragColor')
    edits += _sub(masked, r'\btexture2DProj\s*\(', 'textureProj(')
    edits += _sub(masked, r'\btexture2D\s*\(', 'texture(')
    edits += _sub(masked, r'\btextureCube\s*\(', 'texture(')
    s = _apply(s, edits)

    if stage == 'frag':
        masked = _mask(s)
        if not re.search(r'\bout\b[^;]*\bfragColor\b', masked):
            # Insert after the last leading #version/#extension line. Never after a
            # precision line: those can sit inside an #ifdef (gles_gainmap.frag).
            lines = s.split('\n')
            idx = 1
            for i, line in enumerate(lines[:12]):
                if _LEADING.match(line):
                    idx = i + 1
            lines.insert(idx, 'out mediump vec4 fragColor;')
            s = '\n'.join(lines)
        # an ES 310 fragment shader needs a default float precision; a precision
        # statement inside #ifdef does not count
        if not re.search(r'^[ \t]*precision\s+\w+\s+float\s*;', _mask(_top_level(s)), re.M):
            s = s.replace('#version 310 es', '#version 310 es\nprecision mediump float;', 1)
    return s, None


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit('usage: transform.py <file> <vert|frag>')
    out, err = convert(open(sys.argv[1]).read(), sys.argv[2])
    if err:
        sys.exit(err)
    sys.stdout.write(out)
