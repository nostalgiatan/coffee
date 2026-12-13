"""Differential fuzzer: random token soup is lexed by lexer.cf and by ref_lexer.py
(an independent reimplementation of the same spec); the shape strings must agree and
the structural invariants of check.cf must hold.

    COFFEE=/path/to/coffee2 python3 tools/fuzz.py [seed] [cases]
"""
import os
from pathlib import Path
import random
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from ref_lexer import lex

FRAG = [
    'def', 'c def', 'let', 'del', 'c', 'int', 'float', 'x', 'abc', '_a',
    'take', 'mut', 'mut x', 'take x', 'clone', 'mv', '&mut',
    'True', 'False', 'and', 'or', 'not', ' and\n', ' or\n', 'not ',
    '1', '23', '0x1F', '0b101', '0o7', '1_0', '1.5', '2e3', '1e', '0x', '12ab',
    '.', '..', ',', ':', ';', '(', ')', '[', ']', '{', '}', '+', '-', '*', '/',
    '//', '%', '&', '|', '^', '<', '<<', '<=', '>', '>>', '>=', '=', '==', '!=',
    '->', '::', '~', '"s"', '"a\\n"', '"bad\\q"', '"open', 'f"x"', 'f',
    "'a'", "'\\n'", "'ab'", "'", '@', '@catch(handler)\n', '$', '?', '`', '\\',
    ' ', '  ', '    ', '\n', '\n', '\n    ', '\n        ', '\n  ', '\t', '\r\n',
    '#word', '#', '# comment\n', '/* b */', '/*', '*/', 'é', '单',
]


def gen():
    return ''.join(random.choice(FRAG) for _ in range(random.randint(1, 25)))


def esc(s):
    return s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\r', '\\r').replace('\t', '\\t')


def driver(cases):
    body = ''.join('    show("%s")\n' % esc(c) for c in cases)
    return """use * in dump

def show(src: &str) -> void:
    let t = lex(src)
    if invariants(src, &t) > 0:
        say_byte(33)
    dump_shape(&t)

def main() -> int:
""" + body + '    return 0\n'


def main():
    random.seed(int(sys.argv[1]) if len(sys.argv) > 1 else 1)
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 300
    if count < 1:
        sys.exit('cases must be positive')
    cases = [gen() for _ in range(count)]
    work = HERE.parents[2] / 'target'
    work.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work, prefix='lexer-fuzz-') as directory:
        source = Path(directory) / 'fuzz.cf'
        exe = Path(directory) / 'fuzz'
        source.write_text(driver(cases), encoding='utf8')
        subprocess.run([os.environ.get('COFFEE', 'coffee2'), source, '-I', HERE.parent / 'src',
                        '--static', '-o', exe], check=True)
        shapes = subprocess.check_output([exe], text=True).splitlines()
    if len(shapes) != count:
        sys.exit(f'expected {count} shapes, got {len(shapes)}')
    bad = 0
    for c, got in zip(cases, shapes):
        want = lex(c)
        if want != got:
            bad += 1
            if bad <= 8:
                print('MISMATCH', repr(c), '\n  want', want, '\n  got ', got)
    print('cases', count, 'mismatches', bad)
    return int(bad != 0)


if __name__ == '__main__':
    sys.exit(main())
