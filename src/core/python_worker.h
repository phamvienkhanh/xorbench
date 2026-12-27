#pragma once

// Phần Python đi kèm app: nhận code và input từ app, gọi transform() rồi gửi output về. Xem python.cpp.
// Socket với app ở fd 3. Đầu đọc của một pipe không bao giờ có dữ liệu ở fd 4: đọc được EOF nghĩa là app đã tắt.
inline constexpr const char* pythonWorker = R"PY(
import sys
if sys.path and sys.path[0] == "":
    del sys.path[0]  # thư mục đang mở app có thể có file trùng tên thư viện
import os, operator, signal, threading

BITS = (1, 4, 8, 16, 32, 64)

class Row:
    """One row of a two dimensional state. Reads and writes go to the state."""
    __slots__ = ("_state", "_row")
    def __init__(self, state, row):
        self._state, self._row = state, row
    def __getitem__(self, c):
        s = self._state
        return s._v[s._at(self._row, c)]
    def __setitem__(self, c, x):
        s = self._state
        s._v[s._at(self._row, c)] = operator.index(x) & s._mask
    def __len__(self):
        return self._state.cols
    def __iter__(self):
        return (self[c] for c in range(self._state.cols))
    def __repr__(self):
        return " ".join(self._state._text(x) for x in self)

class State:
    """s[i] for an array, s[r][c] for a matrix. Indexes wrap around, written values are cut to the element size."""
    __slots__ = ("shape", "bits", "order", "fill", "size", "rows", "cols", "_flat", "_mask", "_v")
    def __init__(self, shape, bits, values=None, order="big", fill="rows"):
        if isinstance(shape, (tuple, list)):
            if len(shape) != 2:
                raise ValueError("the shape of a matrix is (rows, columns)")
            shape = (operator.index(shape[0]), operator.index(shape[1]))
        else:
            shape = operator.index(shape)
        self._flat = isinstance(shape, int)
        if bits not in BITS:
            raise ValueError("bits must be 1, 4, 8, 16, 32 or 64")
        if order not in ("big", "little"):
            raise ValueError('order must be "big" or "little"')
        if fill not in ("rows", "columns"):
            raise ValueError('fill must be "rows" or "columns"')
        size = shape if self._flat else shape[0] * shape[1]
        if not self._flat and not (1 <= shape[0] <= 256 and 1 <= shape[1] <= 256):
            raise ValueError("rows and columns must be 1 to 256")
        if not 1 <= size <= 4096:
            raise ValueError("a state has 1 to 4096 elements")
        if size * bits % 8:
            raise ValueError(f"{size} elements of {bits} bit do not fill whole bytes")
        self.shape, self.bits, self.order, self.fill = shape, bits, order, "rows" if self._flat else fill
        self.size, self._mask = size, (1 << bits) - 1
        self.rows, self.cols = (size, 1) if self._flat else shape
        self._v = [0] * size
        if values is None:
            return
        values = [list(row) for row in values] if not self._flat else list(values)
        if len(values) != self.rows or not self._flat and any(len(row) != self.cols for row in values):
            raise ValueError(f"values do not match the shape {self._shape_text()}")
        if self._flat:
            self._v = [operator.index(x) & self._mask for x in values]
        else:
            for r, row in enumerate(values):
                for c, x in enumerate(row):
                    self._v[self._at(r, c)] = operator.index(x) & self._mask
    def _shape_text(self):
        return str(self.size) if self._flat else f"{self.rows}x{self.cols}"
    def _text(self, x):
        return f"{x:0{(self.bits + 3) // 4}X}"
    def _at(self, r, c):
        if type(c) is not int:
            c = self._index(c)
        r %= self.rows
        c %= self.cols
        return r * self.cols + c if self.fill == "rows" else c * self.rows + r
    def _index(self, i):
        try:
            return operator.index(i)
        except TypeError:
            raise TypeError(f"this state is {self._shape_text()}, use " + ("s[i]" if self._flat else "s[r][c]")) from None
    def __getitem__(self, i):
        if type(i) is not int:
            i = self._index(i)
        return self._v[i % self.size] if self._flat else Row(self, i)
    def __setitem__(self, i, x):
        if not self._flat:
            raise TypeError(f"this state is {self._shape_text()}, use s[r][c] = x")
        if type(i) is not int:
            i = self._index(i)
        self._v[i % self.size] = operator.index(x) & self._mask
    def __len__(self):
        return self.rows
    def __iter__(self):
        return iter(self._v[:]) if self._flat else (Row(self, r) for r in range(self.rows))
    def __eq__(self, other):
        if not isinstance(other, State):
            return NotImplemented
        return self.shape == other.shape and self.bits == other.bits and all(
            self._v[self._at(r, c)] == other._v[other._at(r, c)] for r in range(self.rows) for c in range(self.cols))
    __hash__ = None
    def __repr__(self):
        rows = [" ".join(self._text(x) for x in self._v)] if self._flat else [repr(row) for row in self]
        return f"State {self._shape_text()}, {self.bits} bit\n" + "\n".join(rows)
    def copy(self):
        t = State.__new__(State)
        for name in State.__slots__:
            setattr(t, name, getattr(self, name))
        t._v = self._v[:]
        return t
    def to_bytes(self):
        if self.bits == 8:
            return bytes(self._v)
        if self.bits > 8:
            size, order = self.bits // 8, self.order
            return b"".join([x.to_bytes(size, order) for x in self._v])
        per, bits, out = 8 // self.bits, self.bits, bytearray()
        for i in range(0, self.size, per):
            part = self._v[i:i + per]
            if self.order == "little":
                part.reverse()
            b = 0
            for x in part:
                b = b << bits | x
            out.append(b)
        return bytes(out)
    @classmethod
    def load(cls, data, shape, bits, order="big", fill="rows"):
        t = cls(shape, bits, None, order, fill)
        data = bytes(data)
        if len(data) * 8 != t.size * bits:
            raise ValueError(f"{t._shape_text()}, {bits} bit needs {t.size * bits // 8} bytes, got {len(data)}")
        if bits == 8:
            t._v = list(data)
        elif bits > 8:
            n = bits // 8
            t._v = [int.from_bytes(data[i:i + n], order) for i in range(0, len(data), n)]
        else:
            shifts = range(0, 8, bits) if order == "little" else range(8 - bits, -1, -bits)
            t._v = [b >> shift & t._mask for b in data for shift in shifts]
        return t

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

NAMES = {"b": "bytes", "t": "str", "n": "int", "o": "bool", "s": "State"}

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
    flags, bits = data[3], data[4]
    rows, cols = data[5] << 8 | data[6], data[7] << 8 | data[8]
    return State.load(data[9:], (rows, cols) if flags & 1 else rows, bits, "little" if flags & 2 else "big",
                      "columns" if flags & 4 else "rows")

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
    if kind == "s" and isinstance(value, State):
        flags = (0 if value._flat else 1) | (2 if value.order == "little" else 0) | (4 if value.fill == "columns" else 0)
        return b"St\xa7" + bytes([flags, value.bits]) + value.rows.to_bytes(2, "big") + value.cols.to_bytes(2, "big") + value.to_bytes()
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
    space = {"__name__": "function", "State": State, "rotl": rotl, "rotr": rotr, "gf_mul": gf_mul}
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
