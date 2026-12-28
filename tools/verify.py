# SPDX-License-Identifier: MIT
"""Check a restricted set of paths in Ava's verified, pre-machine IR.

This optional adapter has one solver dependency, z3-solver. A result applies
only to the selected body with the inputs, semantics and scope reported here.
"""
import argparse
from dataclasses import dataclass
import json
from pathlib import Path
import subprocess
import sys
import unicodedata

try:
    import z3 as z
except ImportError:
    print("unknown: install z3-solver for python3", file=sys.stderr)
    sys.exit(2)


class Unknown(Exception):
    pass


class Counterexample(Exception):
    pass


def spelling(encoded):
    return bytes.fromhex(encoded).decode("utf-8")


def width(t):
    if t in ("isize", "usize"):
        return 64
    if t in ("u8", "i8", "u16", "i16", "u32", "i32", "u64", "i64"):
        return int(t[1:])
    raise Unknown(f"unsupported integer type {t}")


@dataclass(frozen=True)
class View:
    length: object
    data: object


@dataclass(frozen=True)
class Address:
    index: int


@dataclass(frozen=True)
class Variant:
    tag: int
    payload: tuple


def input_value(label, t):
    if t == "bool":
        return z.Bool(label)
    if t == "callback":
        raise Unknown("indirect call requires a known target")
    if t == "bytes":
        return View(z.BitVec(label + "_len", 64),
                    z.Array(label + "_data", z.BitVecSort(64), z.BitVecSort(8)))
    if t in ("unsupported", "tuple", "record"):
        raise Unknown(f"unmodelled parameter {label} ({t})")
    return z.BitVec(label, width(t))


def resize(value, bits, signed=False):
    if not z.is_bv(value):
        raise Unknown("only integer casts are modelled")
    change = bits - value.size()
    if change < 0:
        return z.Extract(bits-1, 0, value)
    if change == 0:
        return value
    return (z.SignExt if signed else z.ZeroExt)(change, value)


def location(x):
    return f"line {x['line']}, column {x['column']}"


def binary(op, t, a, b):
    signed = t.startswith("i")
    if op == "eq":
        return a == b
    if op == "ne":
        return a != b
    if op == "lt":
        return a < b if signed else z.ULT(a, b)
    if op == "gt":
        return a > b if signed else z.UGT(a, b)
    if op == "le":
        return a <= b if signed else z.ULE(a, b)
    if op == "ge":
        return a >= b if signed else z.UGE(a, b)
    if op == "add":
        return a + b
    if op == "sub":
        return a - b
    if op == "mul":
        return a * b
    if op == "div":
        return a / b if signed else z.UDiv(a, b)
    if op == "rem":
        return z.SRem(a, b) if signed else z.URem(a, b)
    if op == "xor":
        return a ^ b
    if op == "and":
        return a & b
    if op == "or":
        return a | b
    if op == "shl":
        return a << b
    if op == "shr":
        return a >> b if signed else z.LShR(a, b)
    raise Unknown(f"unmodelled operation {op}")


class Check:
    def __init__(self, program, target, opts):
        self.functions = {f["id"]: f for f in program}
        self.target = target
        self.opts = opts
        self.inputs = [input_value(f"p{i}", t)
                       for i, (_, t) in enumerate(target["parameters"])]
        self.solver = z.Solver()
        self.solver.set(timeout=opts.timeout_ms)
        # Only root entry assumptions belong here. Contents remain independent
        # even when two views share the same named length.
        for index, axis, origin, first_axis in target["lengths"]:
            a, b = self.inputs[index], self.inputs[origin]
            if axis or first_axis or not isinstance(a, View) or not isinstance(b, View):
                raise Unknown("unsupported dimension relationship")
            if index != origin:
                self.solver.add(a.length == b.length)
        self.steps = self.queries = self.obligations = 0
        self.induction = False
        self.progress = True
        self.reads = []
        self.cursor = None
        if opts.smt_dir:
            opts.smt_dir.mkdir(parents=True, exist_ok=False)

    def model(self, condition, purpose):
        """A fresh obligation. Never turn solver uncertainty into success."""
        self.queries += 1
        if self.queries > self.opts.budget:
            raise Unknown("query budget exhausted")
        self.solver.push()
        try:
            self.solver.add(condition)
            if self.opts.smt_dir:
                path = self.opts.smt_dir / f"{self.queries:04}-{purpose}.smt2"
                path.write_text(self.solver.to_smt2(), encoding="utf8")
            status = self.solver.check()
            if status == z.unknown:
                raise Unknown("solver " + self.solver.reason_unknown())
            return self.solver.model() if status == z.sat else None
        finally:
            self.solver.pop()

    def witness(self, model):
        observed = []
        for (encoded, t), arg in zip(self.target["parameters"], self.inputs):
            name = spelling(encoded)
            if isinstance(arg, View):
                count = model.eval(arg.length, model_completion=True).as_long()
                observed.append(f"{name}.len={count}")
                for owner, offset in self.reads:
                    if owner is arg:
                        pos = model.eval(offset, model_completion=True).as_long()
                        if pos < count:
                            value = model.eval(arg.data[pos], model_completion=True)
                            observed.append(f"{name}[{pos}]={value}")
                continue
            value = model.eval(arg, model_completion=True)
            if t.startswith("i"):
                value = value.as_signed_long()
            observed.append(f"{name}={str(value).lower()}")
        return ", ".join(dict.fromkeys(observed))

    def require(self, path, condition, x, message, abstract):
        self.obligations += 1
        bad = self.model(z.And(path, z.Not(condition)), "obligation")
        if bad is None:
            return
        detail = f"{message} at {location(x)}"
        if abstract:
            # Failure of our proposed invariant at entry or on a back edge
            # does not establish a violation of the program's contract.
            raise Unknown("insufficient loop invariant for " + detail)
        raise Counterexample(detail + " with " + self.witness(bad))

    def execute(self, fn, args, initial, stack=(), abstract=False):
        """Enumerate feasible control paths. Calls inherit the caller's path."""
        if fn["id"] in stack or len(stack) >= 32:
            raise Unknown("recursive or deep call")
        code = fn["code"]
        roots = {x["yes"] for pc, x in enumerate(code) if x["op"] == "jump" and x["yes"] <= pc}
        header = None
        if self.opts.induct and roots:
            if stack or len(roots) != 1 or fn["locals"] != ["usize"] or len(args) != 1 or not isinstance(args[0], View):
                raise Unknown("induction needs one byte view, one usize local and one loop")
            header, = roots
            if code[header]["op"] != "block" or code[header]["t"] != "-":
                raise Unknown("loop carries a block argument")
        # pc, path, numbered values, mutable cells, back-edge count, induction hypothesis
        work = [(0, initial, {}, {}, 0, abstract)]
        while work:
            pc, path, values, cells, turns, hypothesis = work.pop()
            while True:
                self.steps += 1
                if self.steps > self.opts.budget:
                    raise Unknown("instruction budget exhausted")
                x = code[pc]
                op, t = x["op"], x["t"]
                if pc == header:
                    site = next((inst for inst in code[pc:] if inst["line"]), x)
                    limit = args[0].length
                    i = cells[0]
                    if hypothesis:
                        self.require(path, z.ULE(i, limit), site, "preservation", True)
                        # With both cursors bounded, subtracting from the
                        # length cannot wrap. Compare as unsigned distances.
                        if self.model(z.And(path, z.UGE(limit-i, limit-self.cursor)), "progress") is not None:
                            self.progress = False
                        break
                    self.require(path, z.ULE(i, limit), site, "initialisation", True)
                    self.induction = hypothesis = True
                    self.cursor = z.BitVec("cursor", 64)
                    cells = {0: self.cursor}
                    path = z.And(path, z.ULE(self.cursor, limit))
                if t == "unsupported":
                    raise Unknown(f"unsupported type at {location(x)}")
                if op == "param":
                    value = args[x["param"]]
                elif op == "const":
                    value = z.BoolVal(bool(x["k"])) if t == "bool" else z.BitVecVal(x["k"], width(t))
                elif op == "block":
                    pc += 1
                    continue
                elif op == "store":
                    cells[x["slot"]] = values[x["v"]]
                    pc += 1
                    continue
                elif op == "load":
                    value = cells[x["slot"]]
                elif op == "length":
                    value = values[x["v"]].length
                elif op == "bounds":
                    view = values[x["b"]]
                    value = values[x["v"]]
                    self.require(path, z.ULT(value, view.length), x, "index out of bounds", hypothesis)
                elif op == "byte":
                    view, offset = values[x["slot"]], values[x["offset"]]
                    self.require(path, z.ULT(offset, view.length), x, "invalid byte read", hypothesis)
                    self.reads.append((view, offset))
                    value = view.data[offset]
                elif op == "branch":
                    condition = values[x["v"]]
                    fail = x["no"]
                    if (fail == pc + 1 and fail + 1 < len(code) and
                            code[fail]["op"] == "block" and
                            code[fail+1]["op"] in ("requires", "ensures")):
                        clause = code[fail+1]
                        if x["yes"] <= pc:
                            raise Unknown("unsupported conditional back edge")
                        if clause["op"] == "ensures" or stack:
                            why = ("postcondition failed" if clause["op"] == "ensures"
                                   else "callee precondition failed")
                            self.require(path, condition, clause, why, hypothesis)
                            pc = x["yes"]
                            continue
                    for target, test in ((x["no"], z.Not(condition)), (x["yes"], condition)):
                        if target <= pc:
                            raise Unknown("unsupported conditional back edge")
                        edge = z.And(path, test)
                        if self.model(edge, "path") is not None:
                            work.append((target, edge, values.copy(), cells.copy(), turns, hypothesis))
                    break
                elif op == "jump":
                    target = x["yes"]
                    if target <= pc and target != header:
                        if turns >= self.opts.unroll:
                            raise Unknown("reachable loop back edge beyond unroll limit")
                        turns += 1
                    if t != "-":
                        values[code[target]["out"]] = values[x["v"]]
                    pc = target
                    continue
                elif op == "requires":
                    if stack:
                        self.require(path, False, x, "callee precondition failed", hypothesis)
                    # Reaching a top-level failed requirement excludes this input.
                    break
                elif op == "ensures":
                    self.require(path, False, x, "postcondition failed", hypothesis)
                    break
                elif op == "return":
                    yield path, None if t == "void" else values[x["v"]]
                    break
                elif op == "variant":
                    # Each feasible path carries one known constructor.
                    payload = tuple(values[i] if i is not None else None for i in x["args"])
                    value = Variant(x["tag"], payload)
                elif op in ("is_variant", "payload"):
                    base = values[x["v"]]
                    if not isinstance(base, Variant):
                        raise Unknown("unknown active variant")
                    if op == "is_variant":
                        value = z.BoolVal(base.tag == x["tag"])
                    else:
                        if base.tag != x["tag"]:
                            raise Unknown("inactive payload extraction")
                        value = base.payload[x["index"]]
                elif op == "tuple" and t in ("tuple", "record"):
                    value = tuple(values[i] if i is not None else None for i in x["args"])
                elif op == "project":
                    base = values[x["v"]]
                    if not isinstance(base, tuple):
                        raise Unknown("projection outside product")
                    value = base[x["index"]]
                elif op == "function":
                    value = Address(x["callee"])
                elif op in ("call", "indirect"):
                    if op == "indirect":
                        address = values[x["v"]]
                        if not isinstance(address, Address):
                            raise Unknown("indirect call requires a known target")
                        index = address.index
                    else:
                        index = x["callee"]
                    target = self.functions.get(index)
                    if target is None:
                        raise Unknown(f"no implementation available at {location(x)}")
                    actual = [values[i] if i is not None else None for i in x["args"]]
                    for edge, result in self.execute(target, actual, path, stack+(fn["id"],), hypothesis):
                        saved = values.copy()
                        if t != "void":
                            saved[x["out"]] = result
                        work.append((pc+1, edge, saved, cells.copy(), turns, hypothesis))
                    break
                elif op == "cast":
                    src = values[x["v"]]
                    if t == "bool":
                        raise Unknown("unmodelled cast to bool")
                    value = resize(src, width(t), self.types[fn["id"]][x["v"]].startswith("i"))
                elif op == "not":
                    value = z.Not(values[x["v"]])
                elif op == "neg":
                    value = -values[x["v"]]
                elif op == "invert":
                    value = ~values[x["v"]]
                elif op in ("add","sub","mul","div","rem","lt","le","gt","ge","eq","ne",
                            "shl","shr","and","or","xor"):
                    a, b = values[x["a"]], values[x["b"]]
                    if not ((z.is_bv(a) and z.is_bv(b)) or
                            (z.is_bool(a) and z.is_bool(b) and op in ("eq","ne"))):
                        raise Unknown("unmodelled binary operands")
                    if op in ("div", "rem"):
                        self.require(path, b != 0, x, "zero divisor", hypothesis)
                        if t.startswith("i"):
                            bad = z.And(a == 1 << (width(t)-1), b == -1)
                            self.require(path, z.Not(bad), x, "signed quotient overflow", hypothesis)
                    if op in ("shl", "shr"):
                        self.require(path, z.ULT(b, width(t)), x, "invalid shift count", hypothesis)
                        b = resize(b, width(t))
                    value = binary(op, t, a, b)
                else:
                    raise Unknown(f"unmodelled {op} at {location(x)}")
                values[x["out"]] = value
                pc += 1

    def check(self):
        self.types = {}
        for f in self.functions.values():
            self.types[f["id"]] = {x["out"]: x["t"] for x in f["code"]
                                    if "out" in x and x["op"] not in
                                    ("jump", "branch", "return", "store", "requires", "ensures")}
        returns = sum(1 for _ in self.execute(self.target, self.inputs, z.BoolVal(True)))
        if not returns and not self.induction:
            raise Unknown("no admissible returning input")
        if self.opts.induct and not self.induction:
            raise Unknown("no reachable cursor loop")
        if self.induction:
            print("proved: cursor initialisation, preservation, read safety and normal exits")
            if not self.progress:
                raise Unknown("termination, remaining length need not decrease")
            print("proved: termination by decreasing unsigned remaining length")
        if not self.target["exit"]:
            print("scope: safety only, no declared postcondition")
        print(f"proved: {self.opts.function}, returning paths = {returns}, "
              f"obligations = {self.obligations}, solver queries = {self.queries}")


def run():
    parser = argparse.ArgumentParser(prog="ava verify")
    parser.add_argument("compiler", help=argparse.SUPPRESS)
    parser.add_argument("source")
    parser.add_argument("function")
    parser.add_argument("--timeout-ms", type=int, default=5000)
    parser.add_argument("--budget", type=int, default=10000)
    parser.add_argument("--smt-dir", type=Path)
    parser.add_argument("--as-library", action="store_true")
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--induct", action="store_true")
    modes.add_argument("--unroll", type=int, default=0)
    args = parser.parse_args()
    if min(args.timeout_ms, args.budget) <= 0 or args.unroll < 0:
        raise Unknown("expected positive budgets and a nonnegative unroll limit")
    cmd = [args.compiler, "show", "proof", args.source]
    if args.as_library:
        cmd.extend(["--as-library", "--module", "proof.input"])
    compilation = subprocess.run(cmd, stdout=subprocess.PIPE)
    if compilation.returncode:
        raise Unknown("compiler did not accept this program")
    data = json.loads(compilation.stdout)
    if data["format"] != 2:
        raise Unknown("unsupported IR format")
    program = data["functions"]
    key = unicodedata.normalize("NFC", args.function)
    found = [f for f in program if f["local"] and
             unicodedata.normalize("NFC", spelling(f["name"])) == key]
    if len(found) != 1:
        raise Unknown("select one reachable concrete top-level function in the requested source")
    fn, = found
    print(f"{args.source}:{fn['line']}:{fn['column']}")
    print(f"{args.function} (requires = {fn['entry']}, ensures = {fn['exit']}, "
          f"x86-64 Ava integers, Z3 {z.get_version_string()})")
    Check(program, fn, args).check()


if __name__ == "__main__":
    try:
        run()
    except Counterexample as e:
        print("counterexample:", e)
        sys.exit(1)
    except (Unknown, OSError, KeyError, IndexError, ValueError, AttributeError,
            RecursionError, TypeError, z.Z3Exception) as e:
        print("unknown:", e)
        sys.exit(2)
