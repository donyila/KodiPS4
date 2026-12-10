#!/usr/bin/env python3
"""Unit tests for transform.py. Plain asserts, no test framework needed.

    python3 tests/shader-host/test_transform.py

Exit code 0 when every check passes, 1 otherwise.
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from transform import convert  # noqa: E402

CASES = []


def case(name):
    def deco(fn):
        CASES.append((name, fn))
        return fn
    return deco


def must(text, needle, where=''):
    assert needle in text, '%s: missing %r\n---\n%s' % (where, needle, text)


def must_not(text, needle, where=''):
    assert needle not in text, '%s: found %r\n---\n%s' % (where, needle, text)


@case('vertex attribute and varying')
def _():
    src = '#version 100\nattribute vec4 a_pos;\nvarying vec2 v_tex;\nvoid main(){}\n'
    out, err = convert(src, 'vert')
    assert err is None, err
    must(out, 'in vec4 a_pos;')
    must(out, 'out vec2 v_tex;')
    must_not(out, 'attribute')
    must_not(out, 'varying')


@case('fragment varying and output declaration')
def _():
    src = '#version 100\nprecision mediump float;\nvarying vec2 v_tex;\nvoid main(){ gl_FragColor = vec4(v_tex,0.0,1.0); }\n'
    out, err = convert(src, 'frag')
    assert err is None, err
    must(out, 'in vec2 v_tex;')
    must(out, 'out mediump vec4 fragColor;')
    must(out, 'fragColor = vec4(v_tex,0.0,1.0);')
    must_not(out, 'gl_FragColor')


@case('fragment without a precision statement gets one')
def _():
    src = '#version 100\nvarying vec2 v_tex;\nvoid main(){ gl_FragColor = vec4(1.0); }\n'
    out, err = convert(src, 'frag')
    assert err is None, err
    must(out, 'precision mediump float;')


@case('precision inside conditional compilation')
def _():
    src = ('#version 100\n'
           '#ifdef GL_FRAGMENT_PRECISION_HIGH\n'
           'precision highp float;\n'
           '#else\n'
           'precision mediump float;\n'
           '#endif\n'
           'varying vec2 v_tex;\n'
           'void main(){ gl_FragColor = vec4(v_tex,0.0,1.0); }\n')
    out, err = convert(src, 'frag')
    assert err is None, err
    decl = out.index('out mediump vec4 fragColor;')
    ifdef, endif = out.index('#ifdef GL_FRAGMENT_PRECISION_HIGH'), out.index('#endif')
    assert not (ifdef < decl < endif), \
        'output declaration must not sit inside the conditional block'
    assert decl < out.index('in vec2 v_tex;'), 'declaration must come before the inputs'
    must(out, 'precision highp float;')
    must(out, 'precision mediump float;')


@case('precision inside #ifdef does not count as a default precision')
def _():
    src = ('#version 100\n'
           '#ifdef GL_FRAGMENT_PRECISION_HIGH\n'
           'precision highp float;\n'
           '#endif\n'
           'void main(){ gl_FragColor = vec4(1.0); }\n')
    out, err = convert(src, 'frag')
    assert err is None, err
    must(out, '#version 310 es\nprecision mediump float;')


@case('texture2D, texture2DProj and textureCube')
def _():
    src = ('#version 100\nprecision mediump float;\n'
           'uniform sampler2D a;\nuniform samplerCube c;\n'
           'varying vec2 t;\nvarying vec3 d;\n'
           'void main(){ vec4 x = texture2D(a, t);\n'
           '  vec4 y = texture2DProj(a, vec3(t, 1.0));\n'
           '  vec4 z = textureCube(c, d);\n'
           '  gl_FragColor = x + y + z; }\n')
    out, err = convert(src, 'frag')
    assert err is None, err
    must(out, 'texture(a, t)')
    must(out, 'textureProj(a, vec3(t, 1.0))')
    must(out, 'texture(c, d)')
    must_not(out, 'texture2D(')
    must_not(out, 'textureCube(')


@case('comments are not changed')
def _():
    src = ('#version 100\n'
           '// attribute varying gl_FragColor texture2D textureCube\n'
           '/* a block attribute comment with varying and texture2D(c,s) */\n'
           'precision mediump float;\n'
           'varying vec2 t; /* trailing varying comment */\n'
           'void main(){ gl_FragColor = texture2D(t, t); } // attribute at the end\n')
    out, err = convert(src, 'frag')
    assert err is None, err
    must(out, '// attribute varying gl_FragColor texture2D textureCube')
    must(out, '/* a block attribute comment with varying and texture2D(c,s) */')
    must(out, '/* trailing varying comment */')
    must(out, '// attribute at the end')
    # the comment text is unchanged: 3 x "attribute", 2 x "texture2D"
    assert out.count('attribute') == 3, out
    assert out.count('texture2D') == 2, out
    assert out.count('varying') == 3, out


@case('preprocessor directives are not changed')
def _():
    src = ('#version 100\n'
           '#define SAMPLE texture2D\n'
           '#define VARYING_COUNT 2\n'
           '#if defined(XBMC_YV12) || defined(XBMC_NV12)\n'
           'varying vec2 v_tex;\n'
           '#endif\n'
           'precision mediump float;\n'
           'void main(){ gl_FragColor = vec4(v_tex,0.0,1.0); }\n')
    out, err = convert(src, 'frag')
    assert err is None, err
    must(out, '#define SAMPLE texture2D')
    must(out, '#define VARYING_COUNT 2')
    must(out, '#if defined(XBMC_YV12) || defined(XBMC_NV12)')
    must(out, 'in vec2 v_tex;')


@case('multi-line directive with a continuation is not changed')
def _():
    src = ('#version 100\n'
           '#define ADD(a, b) \\\n'
           '    ((a) + (b)) // varying stays in the macro\n'
           'precision mediump float;\n'
           'void main(){ gl_FragColor = vec4(1.0); }\n')
    out, err = convert(src, 'frag')
    assert err is None, err
    must(out, '#define ADD(a, b) \\')
    must(out, '((a) + (b)) // varying stays in the macro')


@case('identifiers that contain a keyword are not changed')
def _():
    src = ('#version 100\nprecision mediump float;\n'
           'float attributeValue = 1.0;\n'
           'float varyingCount = 2.0;\n'
           'float texture2Dstub = 3.0;\n'
           'void main(){ gl_FragColor = vec4(attributeValue + varyingCount + texture2Dstub); }\n')
    out, err = convert(src, 'frag')
    assert err is None, err
    must(out, 'float attributeValue = 1.0;')
    must(out, 'float varyingCount = 2.0;')
    must(out, 'float texture2Dstub = 3.0;')


@case('a file without #version 100 is rejected')
def _():
    out, err = convert('precision mediump float;\nvoid main(){ gl_FragColor = vec4(1.0); }\n', 'frag')
    assert out is None
    assert err == 'no #version 100'


@case('an unknown stage is rejected')
def _():
    out, err = convert('#version 100\n', 'geom')
    assert out is None
    assert 'unknown stage' in err


@case('an existing output declaration is not duplicated')
def _():
    src = '#version 100\nprecision mediump float;\nout vec4 fragColor;\nvoid main(){ fragColor = vec4(1.0); }\n'
    out, err = convert(src, 'frag')
    assert err is None, err
    assert out.count('out vec4 fragColor;') == 1, out
    assert 'out mediump vec4 fragColor;' not in out, out


def main():
    failed = 0
    for name, fn in CASES:
        try:
            fn()
        except AssertionError as e:
            failed += 1
            print('FAIL  %s\n%s\n' % (name, e))
        else:
            print('ok    %s' % name)
    print('\n%d/%d transform cases passed' % (len(CASES) - failed, len(CASES)))
    return 0 if failed == 0 else 1


if __name__ == '__main__':
    sys.exit(main())
