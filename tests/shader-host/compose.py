import sys, re
sys.path.insert(0,'.')
from transform import convert

base, ins = sys.argv[1], sys.argv[2:]
src, err = convert(open('/tmp/kodishaders/'+base).read(), 'frag')
assert not err, err

def conv_include(name):
    s = open('/tmp/kodishaders/'+name).read()
    assert '#version' not in s, name
    s = re.sub(r'\btexture2D\s*\(', 'texture(', s)
    s = re.sub(r'\bgl_FragColor\b', 'fragColor', s)
    s = re.sub(r'\bvarying\b', 'in', s)
    return s

for name in ins:
    frag = conv_include(name)
    if name == 'gles_dither_body.frag':
        # Kodi inserts at the literal gl_FragColor; after the transform that is the
        # assignment, not the output declaration. Anchor on the assignment.
        m = re.search(r'\n(\s*)fragColor\s*=', src)
        assert m, 'no fragColor assignment'
        i = m.start() + 1
    else:
        i = src.find('void main')
        assert i > 0, (name, 'void main')
    src = src[:i] + frag + '\n' + src[i:]
sys.stdout.write(src)
