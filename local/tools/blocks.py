# Cắt một file C++ thành các khối ở mức ngoài cùng (hàm, struct, khai báo), mỗi khối kèm chú thích ngay trên nó.
import re
def blocks(text):
    out, current, depth_open = [], [], False
    for line in text.split('\n'):
        if not current and not line.strip():
            continue
        current.append(line)
        if line.startswith('//') or line.startswith('template'):
            continue
        code = [l for l in current if not l.startswith('//') and not l.startswith('template')]
        first = code[0] if code else ''
        if line.startswith('}') or (len(code) == 1 and first.rstrip().endswith(';')) or (line.rstrip().endswith(');') and first.startswith('constexpr')):
            out.append('\n'.join(current)); current = []
    assert not current, current[:3]
    return out
def name(block):
    code = '\n'.join(l for l in block.split('\n') if not l.startswith('//') and not l.startswith('template'))
    m = re.match(r'(?:struct|enum|using) (\w+)', code) or re.match(r'const \w+ (\w+) =', code) or re.search(r'(\w+)\(', code) or re.match(r'\w+ (\w+) =', code)
    return m[1]
