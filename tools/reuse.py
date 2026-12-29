"""One local, verified action record per output. Run from the companion root."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def digest(data):
    return hashlib.sha256(data).hexdigest()


def encode(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":")).encode("ascii")


def sources(report):
    """Validate the complete discovery report. A partial report is never a key."""
    header, *rows, end = report.decode("ascii").splitlines()
    magic, version, count = header.split()
    size = int(count)
    if (magic, version, end) != ("ava-deps", "2", "end") or size < 1:
        raise ValueError("expected a complete ava-deps 2 report")
    roots = set()
    core = False
    files = {}
    node = -1
    for row in rows:
        kind, *args = row.split()
        if kind in ("root", "provider"):
            name, raw = args
            if node >= 0 or (raw != "-" and not os.path.isabs(bytes.fromhex(raw))):
                raise ValueError("invalid library binding")
            if kind == "root":
                if name in roots:
                    raise ValueError("duplicate library root")
                roots.add(name)
        elif kind == "package":
            index, = args
            if node >= 0 or not 0 < int(index) < size:
                raise ValueError("invalid package identity")
        elif kind == "core":
            root, = args
            if core or node >= 0 or not 0 <= int(root) < size:
                raise ValueError("invalid prelude")
            core = True
        elif kind in ("file", "folder"):
            index, raw = args
            node += 1
            path = os.fsdecode(bytes.fromhex(raw))
            if int(index) != node or not os.path.isabs(path):
                raise ValueError("invalid module")
            folder = kind == "folder"
            if not folder:
                data = Path(path).read_bytes()
                files[path] = digest(data)
        else:
            owner, target, *site = args
            if node < 0 or int(owner) != node or not 0 <= int(target) < size:
                raise ValueError("invalid edge")
            if folder:
                if kind != "contains" or site:
                    raise ValueError("invalid membership")
            else:
                line, col, offset, spelling = site
                i, text = int(offset), bytes.fromhex(spelling)
                if (kind != "import" or min(int(line), int(col)) < 1 or i < 0 or
                        not text or data[i:i+len(text)] != text):
                    raise ValueError("import differs from snapshot")
    if node + 1 != size or roots != {"core", "std"}:
        raise ValueError("incomplete module table")
    return files


def snapshot(ava, action, inputs, flags):
    config = subprocess.check_output([ava, "show", "config", *flags])
    if action == "link":
        graph = b""
        files = {name: digest(Path(name).read_bytes()) for name in inputs}
    else:
        graph = subprocess.check_output([ava, "show", "dependencies", *inputs, *flags])
        files = sources(graph)
    return dict(schema=2, compiler=digest(ava.read_bytes()), cwd=os.getcwd(),
                action=action, inputs=inputs, flags=flags, config=config.hex(),
                graph=digest(graph), files=files)


def lookup(record, current):
    try:
        header, data = record.read_bytes().split(b"\n", 1)
        meta = json.loads(header)
        old = meta["request"]
        if digest(encode(old) + b"\n" + data) != meta["checksum"]:
            return None, "damaged record"
        if encode(old) == encode(current):
            return data, "request, inputs and artifact match"
        for field in ("schema", "compiler", "cwd", "action", "inputs", "flags", "config", "graph"):
            if old[field] != current[field]:
                return None, field + " changed"
        for path, value in current["files"].items():
            if old["files"].get(path) != value:
                return None, f"contents changed {path!r}"
        return None, "input set changed"
    except FileNotFoundError:
        return None, "empty record"
    except (ValueError, TypeError, AttributeError, KeyError, RecursionError):
        return None, "damaged record"


def publish(path, data):
    # Everything happens beside the destination, including staging.
    with tempfile.TemporaryDirectory(dir=path.parent) as tmp:
        stage = Path(tmp) / "result"
        stage.write_bytes(data)
        stage.replace(path)


def compile_action(ava, action, inputs, flags, directory):
    if action == "interface":
        return subprocess.check_output([ava, "show", "interface", *inputs, *flags])
    command = ["emit", "obj"] if action == "obj" else [action]
    with tempfile.TemporaryDirectory(dir=directory) as tmp:
        stage = Path(tmp) / "result"
        subprocess.run([ava, *command, *inputs, stage, *flags], check=True)
        return stage.read_bytes()


def main(record, output, action, *args):
    if action not in ("build", "obj", "interface", "link"):
        raise ValueError("expected build, obj, interface or link")
    split = next((i for i, arg in enumerate(args) if arg.startswith("--")), len(args))
    inputs, flags = list(args[:split]), list(args[split:])
    if not inputs or (action != "link" and len(inputs) != 1) or "--" in flags:
        raise ValueError("supply one source or an ordered list of objects, then options")
    ava = Path(os.environ.get("AVA", "./ava")).absolute()
    record, output = Path(record), Path(output)
    request = snapshot(ava, action, inputs, flags)
    protected = [ava, Path(__file__), *map(Path, request["files"])]
    for dest in (record, output):
        if dest.is_symlink() or any(dest.resolve() == f.resolve() or
                                    (dest.exists() and f.exists() and dest.samefile(f)) for f in protected):
            raise ValueError(f"choose a separate destination for {dest}")
        protected.append(dest)
    data, reason = lookup(record, request)
    result = "hit"
    if data is None:
        result = "miss"
        data = compile_action(ava, action, inputs, flags, output.parent)
        if request != snapshot(ava, action, inputs, flags):
            raise ValueError("inputs changed during build")
        header = dict(request=request, checksum=digest(encode(request) + b"\n" + data))
        publish(record, encode(header) + b"\n" + data)
    publish(output, data)
    print(f"{result} {action} {output}: {reason}")


if __name__ == "__main__":
    if len(sys.argv) < 5:
        sys.exit("usage: reuse.py RECORD OUTPUT ACTION INPUT... [AVA_OPTIONS...]")
    try:
        main(*sys.argv[1:])
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
    except (ValueError, OSError) as error:
        sys.exit(f"reuse: {error}")
