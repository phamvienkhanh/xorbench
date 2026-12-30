#pragma once

// Phần Python đi kèm app: nhận code và input từ app, gọi transform() rồi gửi output về. Xem python.cpp.
// Socket với app ở fd 3. Đầu đọc của một pipe không bao giờ có dữ liệu ở fd 4: đọc được EOF nghĩa là app đã tắt.
inline constexpr const char* pythonWorker = R"PY(
import sys
if sys.path and sys.path[0] == "":
    del sys.path[0]  # thư mục đang mở app có thể có file trùng tên thư viện
import os, operator, signal, threading

def rotl(x, n, bits):
    """Rotate x left by n, as a number of this many bits."""
    x &= (1 << bits) - 1
    n %= bits
    return (x << n | x >> bits - n) & (1 << bits) - 1

def rotr(x, n, bits):
    """Rotate x right by n, as a number of this many bits."""
    return rotl(x, -n, bits)

def gf_mul(a, b, poly=0x11B):
    """Multiply in the binary field of this polynomial. The default is the one of AES."""
    if a < 0 or b < 0 or poly < 2:
        raise ValueError("gf_mul takes numbers from 0 and a polynomial from 2")
    top, result = 1 << poly.bit_length() - 1, 0
    while a >= top:
        a ^= poly << a.bit_length() - poly.bit_length()
    while b:
        if b & 1:
            result ^= a
        a <<= 1
        b >>= 1
        if a & top:
            a ^= poly
    return result

# --- giao thức

class Fail(Exception):
    pass

class Printed:
    """Giữ 64 KB đầu của những gì code in ra."""
    encoding, errors = "utf-8", "replace"
    def __init__(self):
        self.clear()
    def clear(self):
        self.parts, self.left, self.cut = [], 65536, False
    def write(self, text):
        data = text.encode("utf-8", "replace") if self.left > 0 else b""
        self.cut = self.cut or len(data) > self.left or not self.left and bool(text)
        self.parts.append(data[:self.left])
        self.left -= len(self.parts[-1])
        return len(text)
    def flush(self):
        pass
    def isatty(self):
        return False
    def take(self):
        text = b"".join(self.parts).decode("utf-8", "ignore").encode()
        return text + (b"\n... the rest is not kept" if self.cut else b"")

NAMES = {"b": "bytes", "t": "str", "n": "int", "o": "bool"}

def read_value(kind, name, data):
    if kind == "b":
        return data
    if kind == "o":
        return data == b"\1"
    if kind == "t":
        try:
            return data.decode()
        except UnicodeDecodeError:
            raise Fail(f'Input "{name}" is not UTF-8 text')
    if kind == "n":
        try:
            return int(data)
        except ValueError:
            raise Fail(f'Input "{name}" is not a whole number')

def write_value(kind, name, value):
    if kind == "b" and isinstance(value, (bytes, bytearray)):
        return bytes(value)
    if kind == "o" and isinstance(value, bool):
        return b"\1" if value else b"\0"
    if kind == "t" and isinstance(value, str):
        try:
            return value.encode()
        except UnicodeEncodeError:
            raise Fail(f'Output "{name}" has characters that cannot be written as UTF-8')
    if kind == "n" and not isinstance(value, bool):
        try:
            number = operator.index(value)
        except TypeError:
            pass
        else:
            if not -1 << 63 <= number < 1 << 64:
                raise Fail(f'Output "{name}" does not fit in 64 bits')
            return str(number).encode()
    raise Fail(f'Output "{name}" must be {NAMES[kind]}, got {type(value).__name__}')

printed = Printed()
functions = {}

def load(code):
    if code in functions:
        return functions[code]
    space = {"__name__": "function", "rotl": rotl, "rotr": rotr, "gf_mul": gf_mul}
    exec(compile(code, "<function>", "exec"), space)
    found = space.get("transform")
    if not callable(found):
        raise Fail("Write a function named transform")
    if len(functions) >= 64:
        functions.clear()
    functions[code] = found
    return found

def check_names(function, inputs):
    code = getattr(function, "__code__", None)
    if code is None:
        return
    wanted = code.co_varnames[:code.co_argcount + code.co_kwonlyargcount]
    if not code.co_flags & 0x08:
        for name in inputs:
            if name not in wanted:
                raise Fail(f'transform() has no parameter "{name}"')
    defaults = len(function.__defaults__ or ())
    needed = set(code.co_varnames[:code.co_argcount - defaults]) | (
        set(code.co_varnames[code.co_argcount:code.co_argcount + code.co_kwonlyargcount]) - set(function.__kwdefaults__ or ()))
    for name in wanted:
        if name in needed and name not in inputs:
            raise Fail(f'transform() needs "{name}": add an input with this name')

def call(fields):
    function = load(fields[0].decode("utf-8", "surrogateescape"))
    inputs, outputs = {}, []
    for port, value in zip(fields[1::2], fields[2::2]):
        port = port.decode()
        if port[0] == "i":
            inputs[port[2:]] = read_value(port[1], port[2:], value)
        else:
            outputs.append((port[1], port[2:]))
    check_names(function, inputs)
    result = function(**inputs)
    if not isinstance(result, dict):
        raise Fail(f'transform() must return a dict such as {{"out": out}}, got {type(result).__name__}')
    known = [name for _, name in outputs]
    for name in result:
        if name not in known:
            raise Fail(f'transform() returned "{name}", which is not an output')
    for name in known:
        if name not in result:
            raise Fail(f'Output "{name}" is missing from the returned dict')
    return [write_value(kind, name, result[name]) for kind, name in outputs]

def explain(e):
    """Thông báo lỗi và số dòng trong code của node, 0 = không rõ."""
    if isinstance(e, Fail):
        return str(e), 0
    line = 0
    if isinstance(e, SyntaxError) and e.filename == "<function>":
        line, text = e.lineno or 0, e.msg
    else:
        try:
            text = str(e)
        except Exception:
            text = ""
    trace = e.__traceback__
    while trace is not None and not isinstance(e, SyntaxError):
        if trace.tb_frame.f_code.co_filename == "<function>":
            line = trace.tb_lineno
        trace = trace.tb_next
    return type(e).__name__ + (": " + text[:1000] if text else ""), line

def main():
    sys.stdout = sys.stderr = printed
    for fd in (3, 4):
        os.set_inheritable(fd, False)
    def watch():
        try:
            os.read(4, 1)
        finally:
            os.killpg(0, signal.SIGKILL)  # cả những chương trình mà code đã mở
    threading.Thread(target=watch, daemon=True).start()
    source, target = os.fdopen(3, "rb"), os.fdopen(os.dup(3), "wb")
    def number(size=8):
        data = source.read(size)
        if len(data) < size:
            os._exit(0)
        return int.from_bytes(data, "little")
    def send(fields):
        target.write(len(fields).to_bytes(8, "little"))
        for field in fields:
            target.write(len(field).to_bytes(8, "little"))
            target.write(field)
        target.flush()
    send([b"%d.%d.%d" % sys.version_info[:3]])
    while True:
        fields = [source.read(number()) for _ in range(number())]
        printed.clear()
        sys.stdout = sys.stderr = printed
        try:
            answer, error, line = call(fields), "", 0
        except BaseException as e:
            answer, (error, line) = [], explain(e)
        fields = None
        send([error.encode("utf-8", "replace"), str(line).encode(), printed.take()] + answer)

main()
)PY";
