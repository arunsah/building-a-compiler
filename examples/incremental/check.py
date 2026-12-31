"""Differential checks from the companion root. Only scratch files are changed."""
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

ROOT = Path.cwd()
AVA = Path(os.environ.get("AVA", "./ava")).absolute()
NATIVE = platform.system() == "Linux" and platform.machine() == "x86_64"
DRIVER = ROOT / "tools/reuse.py"


def command(*args, fail=False):
    r = subprocess.run(args, capture_output=True)
    if fail:
        assert r.returncode and r.stderr, args
        return r.stderr
    elif r.returncode:
        raise AssertionError((args, r.stderr.decode(errors="replace")))
    return r.stdout


def check(out, expected, action, *args, value=None):
    record = out + ".record"
    path = Path(out)
    saved = [p.read_bytes() if p.exists() else None for p in (path, Path(record))]
    log = command(sys.executable, "-B", DRIVER, record, out, action, *args, fail=expected == "fail")
    if expected == "fail":
        assert saved == [p.read_bytes() if p.exists() else None for p in (path, Path(record))]
        return log
    print(log.decode().strip())
    assert log.startswith(expected.encode()), log
    with tempfile.TemporaryDirectory() as tmp:
        clean = Path(tmp) / "clean"
        if action == "interface":
            data = command(AVA, "show", "interface", *args)
        else:
            cmd = ["emit", "obj"] if action == "obj" else [action]
            command(AVA, *cmd, *args, clean)
            data = clean.read_bytes()
    assert path.read_bytes() == data
    if value is not None and NATIVE:
        path.chmod(0o755)
        assert subprocess.run([path.resolve()]).returncode == value


def diamond():
    shutil.copytree(ROOT / "examples/modules/diamond", "source with spaces")
    source = Path("source with spaces/main.ava")
    shared = source.with_name("shared.ava")
    flags = [source, "--no-prelude"]
    edges = command(AVA, "show", "dependencies", *flags)
    assert edges.startswith(b"ava-deps 2 4\n") and edges.count(b"\nimport ") == 4
    assert b'"././shared.ava"'.hex().encode() in edges
    check("app", "miss", "build", *flags, value=42)
    Path("app").write_bytes(b"stale")
    check("app", "hit", "build", *flags, value=42)
    # Eviction leaves an output but no record. Rebuild without weakening alias checks.
    Path("app.record").unlink()
    check("app", "miss", "build", *flags, value=42)
    os.link("app", "alias")
    command(sys.executable, DRIVER, "alias", "app", "build", *flags, fail=True)
    command(sys.executable, DRIVER, "absent", "absent", "build", *flags, fail=True)
    before = shared.stat()
    shared.write_bytes(shared.read_bytes().replace(b"{ 7 }", b"{ 8 }"))
    os.utime(shared, ns=(before.st_atime_ns, before.st_mtime_ns))
    assert (before.st_size, before.st_mtime_ns) == (shared.stat().st_size, shared.stat().st_mtime_ns)
    assert command(AVA, "show", "dependencies", *flags) == edges
    assert command(AVA, "eval", *flags).strip() == b"48"
    check("app", "miss", "build", *flags, value=48)
    valid = shared.read_bytes()
    for bad in (b'import "./left.ava"\n', b"pub fn unit() -> i32 { missing() }\n"):
        shared.write_bytes(bad)
        check("app", "fail", "build", *flags)
    shared.write_bytes(valid)
    check("app", "hit", "build", *flags)
    check("app", "fail", "build", *flags, "--target", "unknown")
    check("app", "miss", "build", *flags, "--contracts=off")
    check("app", "miss", "build", *flags, "--target", "x86_64-linux")
    Path("app.record").write_bytes(Path("app.record").read_bytes()[:-1])
    check("app", "miss", "build", *flags, "--target", "x86_64-linux")
    probe = Path("other-compiler").absolute()
    # Same answers, different compiler entry point.
    probe.write_text('#!/bin/sh\nexec "$BASE_AVA" "$@"\n')
    os.environ["BASE_AVA"] = str(AVA)
    probe.chmod(0o755)
    os.environ["AVA"] = str(probe)
    check("app", "miss", "build", *flags, "--target", "x86_64-linux")
    os.environ["AVA"] = str(AVA)
    command(sys.executable, DRIVER, "other", shared, "build", *flags, fail=True)
    assert shared.read_bytes() == valid


def library():
    Path("provider.ava").write_text("pub fn value(x: i32 = 40) -> i32 { x + 2 }\n")
    Path("client.ava").write_text('import "./api.ava"\nfn main() -> i32 { api.value() }\n')
    flags = ["provider.ava", "--as-library", "--module", "lab.sample", "--no-prelude"]
    for expected, client, value in [("miss", "miss", 42), ("hit", "hit", 42),
                                     ("miss", "hit", 43), ("miss", "miss", 23)]:
        if value == 43:
            Path("provider.ava").write_text("pub fn value(x: i32 = 40) -> i32 { x + 3 }\n")
        if value == 23:
            Path("provider.ava").write_text("pub fn value(x: i32 = 20) -> i32 { x + 3 }\n")
        check("provider.o", expected, "obj", *flags)
        check("api.ava", expected, "interface", *flags)
        check("client.o", client, "obj", "client.ava", "--no-prelude")
        check("linked", expected, "link", "client.o", "provider.o", value=value)
    check("linked", "fail", "link", "client.o")


def bindings():
    # The importer keeps using the original source while the checker changes
    # which file may supply a builtin. Check for equal failures, not just misses.
    shutil.copytree("lib", "runtime")

    def redirect(name, source, link, first, second, flags, reason):
        src = Path(name + ".ava")
        src.write_text(f'import "{source}"\nfn main() -> i32 {{ 42 }}\n')
        args = [src, *flags]
        link.symlink_to(first)
        before = command(AVA, "show", "dependencies", *args)
        check(name, "miss", "build", *args, value=42)
        check(name, "hit", "build", *args, value=42)
        link.unlink()
        link.symlink_to(second)
        after = command(AVA, "show", "dependencies", *args)
        assert before != after
        assert before.partition(b"\nfile 0 ")[2] == after.partition(b"\nfile 0 ")[2]
        fresh = subprocess.run([AVA, "build", *args, name + ".clean"], capture_output=True)
        assert fresh.returncode and reason in fresh.stderr, fresh.stderr
        assert reason in check(name, "fail", "build", *args)

    redirect("core", "./lib/core", Path("selected"), "lib", "runtime",
             ["--no-prelude", "--lib-root", "selected"], b"selected core")
    link = Path("runtime/std/memory")
    link.rename(link.with_name("other"))
    redirect("provider", "./lib/std/memory/memory.ava", link, Path("lib/std/memory").resolve(),
             "other", ["--lib-root", "runtime"], b"private std/memory")

    # Same-named source packages can also provide type identities.
    Path("local").mkdir()
    Path("local/sample.ava").write_text("pub fn number() -> i32 { 42 }\n")
    Path("entry.ava").write_text('import "./local/sample.ava"\nfn main() -> i32 { sample.number() }\n')
    options = ["entry.ava", "--no-prelude", "--lib-root", "runtime"]
    check("sample", "miss", "build", *options)
    Path("runtime/std/sample").symlink_to(Path("local").resolve())
    assert b"\npackage 1\n" in command(AVA, "show", "dependencies", *options)
    check("sample", "miss", "build", *options)
    check("sample", "hit", "build", *options)


def roots():
    real = command(AVA, "show", "dependencies", ROOT / "examples/names/tokens.ava")
    assert b"\ncore " in real and b"\ncontains " in real
    assert real.endswith(b"end\n")
    shutil.copytree(ROOT / "lib", "lib")
    flags = [ROOT / "examples/modules/diamond/main.ava", "--lib-root", "lib"]
    check("prelude", "miss", "build", *flags)
    check("prelude", "hit", "build", *flags)
    with open("lib/core/core.ava", "a") as f:
        f.write("\n")
    check("prelude", "miss", "build", *flags)
    Path("lib/core/more.ava").write_text("pub fn other_helper() -> i32 { 1 }\n")
    check("prelude", "miss", "build", *flags)
    check("prelude", "miss", "build", flags[0], "--lib-root", ROOT / "lib")
    shutil.copytree(ROOT / "examples/incremental/model", "model")
    for expected in ("miss", "hit", "miss"):
        if expected == "miss" and Path("model-bin").exists():
            p = Path("model/gradient.ava")
            p.write_text(p.read_text().replace("2 * x", "3 * x"))
        check("model-bin", expected, "build", "model/main.ava", "--no-prelude",
              value=63 if "3 * x" in Path("model/gradient.ava").read_text() else 42)


if __name__ == "__main__":
    os.environ["AVA"] = str(AVA)
    with tempfile.TemporaryDirectory() as tmp:
        os.chdir(tmp)
        diamond()
        library()
        roots()
        bindings()
        os.chdir(ROOT)
    print("PASS clean equivalence, invalidation and preserved outputs", "native" if NATIVE else "host")
