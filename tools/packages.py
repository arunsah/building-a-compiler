"""Stage a standalone program's exact source dependencies from a local mirror."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from reuse import digest, encode, sources

AVA = Path(os.environ.get("AVA", "./ava")).absolute()


def inventory(root):
    """Include membership, even empty directories. No links in a released store."""
    result = {}
    for entry in root.rglob("*"):
        name = entry.relative_to(root).as_posix()
        if entry.is_symlink():
            raise ValueError(f"unexpected link {name}")
        if entry.is_dir():
            result[name] = None
        elif entry.is_file():
            result[name] = digest(entry.read_bytes())
        else:
            raise ValueError(f"unexpected entry {name}")
    return result


def graph(source, directory):
    report = subprocess.check_output([AVA, "show", "dependencies", source,
                                      "--packages", directory])
    files = sources(report)
    # Compare both the edges and the byte contents after relocating the store.
    rows, selected, releases = [], {}, {}
    for row in report.decode("ascii").splitlines():
        kind, *fields = row.split()
        if kind in ("file", "folder"):
            index, raw = fields
            path = Path(os.fsdecode(bytes.fromhex(raw)))
            value = files[str(path)] if kind == "file" else None
            if directory in path.parents:
                relative = path.relative_to(directory)
                if len(relative.parts) < 2 or "@" not in relative.parts[1]:
                    raise ValueError(f"expected a package release under {directory}")
                domain, release = relative.parts[:2]
                name, version = release.split("@", 1)
                if releases.setdefault((domain, name), version) != version:
                    raise ValueError(f"conflicting releases for {domain}/{name}")
                if len(relative.parts) == 2 and kind != "folder":
                    raise ValueError(f"expected a package directory for {relative}")
                selected[relative] = value
                rows.append((kind, index, "package", relative, value))
            else:
                rows.append((kind, index, "local", path, value))
        else:
            rows.append(row)
    return rows, selected


def fetch(source, mirror, store):
    mirror = mirror.resolve(strict=True)
    if not mirror.is_dir() or mirror in store.resolve().parents:
        raise ValueError("use a separate mirror directory")
    if store.exists() or store.is_symlink():
        raise ValueError("choose a new store, the previous snapshot is immutable")
    before, selected = graph(source, mirror)
    if not selected:
        raise ValueError("no package inputs found")
    with tempfile.TemporaryDirectory(dir=store.parent) as tmp:
        stage = Path(tmp).resolve() / "edition"
        root = stage / "packages"
        for name, expected in selected.items():
            destination = root / name
            if expected is None:
                destination.mkdir(parents=True, exist_ok=True)
            else:
                data = (mirror / name).read_bytes()
                if digest(data) != expected:
                    raise ValueError(f"{name} changed while fetching")
                destination.parent.mkdir(parents=True, exist_ok=True)
                destination.write_bytes(data)
        if graph(source, root)[0] != before:
            raise ValueError("dependency graph changed while fetching")
        subprocess.run([AVA, "check", source, "--packages", root], check=True)
        receipt = encode(dict(version=1, entries=inventory(root))) + b"\n"
        (stage / "receipt").write_bytes(receipt)
        stage.rename(store)
    print("snapshot", digest(receipt))


def verify(store):
    root = store / "packages"
    if root.is_symlink() or not root.is_dir():
        raise ValueError("missing package directory")
    receipt = (store / "receipt").read_bytes()
    if encode(dict(version=1, entries=inventory(root))) + b"\n" != receipt:
        raise ValueError("package files differ from receipt")
    return root, digest(receipt)


def main(args):
    if len(args) == 4 and args[0] == "fetch":
        fetch(*map(Path, args[1:]))
    elif len(args) == 2 and args[0] == "verify":
        print("snapshot", verify(Path(args[1]))[1])
    elif len(args) >= 4 and args[0] == "offline" and args[2] in ("show", "check", "run", "eval", "build", "emit"):
        root, _ = verify(Path(args[1]))
        # Everything after the separator belongs to the application.
        end = args.index("--", 3) if "--" in args[3:] else len(args)
        if "--packages" in args[3:end]:
            raise ValueError("offline selects the package directory")
        subprocess.run([AVA, args[2], "--packages", root, *args[3:]], check=True)
    else:
        raise ValueError("usage: packages.py fetch SOURCE MIRROR STORE | verify STORE | "
                         "offline STORE COMMAND ...")


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
    except (OSError, ValueError) as error:
        sys.exit(f"packages: {error}")
