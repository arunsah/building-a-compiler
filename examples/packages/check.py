"""Replay two independent trees and compare untouched output bytes."""
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

ROOT = Path.cwd()
AVA = Path(os.environ.get("AVA", "./ava")).absolute()
PACKAGE = [sys.executable, "-B", ROOT/"tools/packages.py"]
REUSE = [sys.executable, "-B", ROOT/"tools/reuse.py"]
EX = ROOT/"examples/packages"
RASTER = Path("avalang.io/raster@1.0.0/raster.ava")
NATIVE = platform.system() == "Linux" and platform.machine() == "x86_64"


def run(*args, error=None):
    r = subprocess.run(args, capture_output=True)
    if error is not None:
        assert r.returncode and error in r.stderr, (args, r.stderr)
        return r.stderr
    assert r.returncode == 0, (args, r.stderr)
    return r.stdout


def native(file, value):
    if not NATIVE:
        return b""
    file.chmod(0o755)
    result = subprocess.run([file], capture_output=True)
    assert result.returncode == value, (file, result)
    return result.stderr


def packages(tmp, first, other):
    mirror = tmp/"mirror"
    shutil.copytree(EX/"mirror", mirror)
    program, store = first/"app/chart.ava", first/"store"
    program.parent.mkdir()
    shutil.copyfile(EX/"chart.ava", program)
    run(AVA, "check", program, error=b"package store required")
    raster = mirror/RASTER
    data = raster.read_bytes()
    raster.unlink()
    raster.parent.rmdir()
    run(*PACKAGE, "fetch", program, mirror, store, error=b"raster")
    assert not store.exists()
    raster.parent.mkdir()
    raster.write_bytes(data.replace(b"height {", b"missing {"))
    run(*PACKAGE, "fetch", program, mirror, store, error=b"missing")
    assert not store.exists()
    raster.write_bytes(data)
    unused = mirror/"other.io/unrelated@2.0.0"
    unused.mkdir(parents=True)
    (unused/"bad.ava").write_text("bad")
    fetch = run(*PACKAGE, "fetch", program, mirror, store)
    assert not (store/"packages/other.io").exists()
    assert fetch.endswith(run(*PACKAGE, "verify", store))
    argc = ROOT/"examples/process/argc.ava"
    # A nonzero application status survives the offline wrapper.
    app = subprocess.run([*PACKAGE, "offline", store, "run", argc,
                          "--", "two words", "--packages"], capture_output=True)
    assert (app.returncode, app.stdout, app.stderr) == (2, b"", b""), app
    assert run(*PACKAGE, "offline", store, "eval", argc, "--", "--packages").strip() == b"1"
    run(*PACKAGE, "offline", store, "run", argc, "--packages", mirror, "--", "--packages",
        error=b"offline selects")
    assert list(program.parent.iterdir()) == [program]
    print(fetch.decode().strip())
    run(*PACKAGE, "fetch", program, mirror, store, error=b"new store")
    old = (store/"receipt").read_bytes()
    cache, out = first/"record", first/"binary"
    def build(folder, mode, expected):
        p = folder/"app/chart.ava"
        check = [*PACKAGE, "offline", folder/"store"]
        assert run(*check, "eval", p).strip() == str(expected).encode()
        output = folder/"clean"
        run(*check, "build", p, output, "--reproducible")
        log = run(*REUSE, cache, out, "build", p, "--packages", folder/"store/packages",
                  "--reproducible")
        assert log.startswith(mode), log
        assert output.read_bytes() == out.read_bytes()
        native(output, expected)
        output.unlink()
        return out.read_bytes()
    baseline = build(first, b"miss", 42)
    assert build(first, b"hit", 42) == baseline
    original = program.read_bytes()
    program.write_bytes(original.replace(b"plot.bars", b"plot.missing"))
    failed_build = first/"no-program"
    run(*PACKAGE, "offline", store, "build", program, failed_build, error=b"missing")
    assert not failed_build.exists() and out.read_bytes() == baseline
    assert (store/"receipt").read_bytes() == old
    program.write_bytes(original)
    raster.write_bytes(data.replace(b"<= height", b"< height"))
    assert build(first, b"hit", 42) == baseline
    replacement = tmp/"revision"
    run(*PACKAGE, "fetch", program, mirror, replacement)
    assert (replacement/"receipt").read_bytes() != old
    assert run(*PACKAGE, "offline", replacement, "eval", program).strip() == b"31"
    shutil.copytree(first/"app", other/"app")
    shutil.copytree(store, other/"store")
    mirror.rename(tmp/"removed")
    assert build(other, b"miss", 42) == baseline
    extra = other/"store/packages"/RASTER.parent/"new.ava"
    extra.write_text("// a new folder member\n")
    run(*PACKAGE, "verify", other/"store", error=b"differ from receipt")
    extra.unlink()
    modified = other/"store/packages"/RASTER
    modified.write_bytes(data.replace(b"<= height", b"< height"))
    failed = other/"failed"
    run(*PACKAGE, "offline", other/"store", "build", other/"app/chart.ava", failed,
        error=b"differ from receipt")
    assert not failed.exists()
    # The lower-level compiler accepts a working tree. Its cache still has to miss.
    log = run(*REUSE, cache, out, "build", other/"app/chart.ava", "--packages",
              other/"store/packages", "--reproducible")
    assert b"contents changed" in log and b"raster.ava" in log
    assert out.read_bytes() != baseline
    native(out, 31)
    modified.unlink()
    run(*PACKAGE, "verify", other/"store", error=b"differ from receipt")
    assert (store/"receipt").read_bytes() == old
    assert list(program.parent.iterdir()) == [program]
    print("chart: clean = warm = relocated", len(baseline), "bytes, transitive edit 42 -> 31")


def spellings(tmp):
    root = tmp/"removed"
    source = tmp/"names.ava"
    def check(text, error=None):
        source.write_text(text)
        return run(AVA, "eval", source, "--packages", root, error=error)
    for spelling in ["plot", "plot@1.2", "plot@01.2.3", "plot@1.2.3/..", "plot@1.2.3//x"]:
        check(f'import "avalang.io/{spelling}"\nfn main() -> i32 {{ 1 }}', b"expected domain")
    check('import "avalang.io/plot@9.9.9"\nfn main() -> i32 { 0 }', b"cannot resolve")
    result = check('import "avalang.io/plot@0.3.2"\nimport "avalang.io/raster@2.0.0"\n'
                   'fn main() -> i32 { 0 }', b"conflicting release")
    assert b"first requested avalang.io/raster@1.0.0" in result
    themes = root/"avalang.io/plot@0.3.2/themes"
    themes.mkdir()
    (themes/"light.ava").write_text("pub fn count() -> i32 { 2 }\n")
    assert check('import "avalang.io/plot@0.3.2/themes"\nimport "avalang.io/plot@0.3.2" as p\n'
                 'fn main() -> i32 { themes.count() + 40 }') == b"42\n"
    print("exact spellings, submodule, namespace inference and conflicts passed")


def boundaries(tmp):
    root = tmp/"releases"
    source = tmp/"selection.ava"
    store = tmp/"selection-store"

    def put(name, text):
        path = root/name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text + "\n")

    def reject(reason):
        run(AVA, "check", source, "--packages", root, error=reason)
        run(*PACKAGE, "fetch", source, root, store, error=reason)
        assert not store.exists()

    put("lab.io/sample@1.0.0", "pub fn value() -> i32 { 42 }")
    source.write_text('import "lab.io/sample@1.0.0"\nfn main() -> i32 { sample.value() }\n')
    reject(b"expected a package directory")

    put("lab.io/piece@1.0.0/value.ava", "pub fn value() -> i32 { 40 }")
    put("lab.io/piece@2.0.0/value.ava", "pub fn value() -> i32 { 2 }")
    source.write_text('import "lab.io/sum@1.0.0"\nimport "lab.io/piece@1.0.0"\n'
                      'fn main() -> i32 { sum.second() + piece.value() }\n')
    helper = "lab.io/sum@1.0.0/helper.ava"
    put(helper, 'import "../piece@2.0.0" as other\npub fn second() -> i32 { other.value() }')
    reject(b"exact package import")
    put(helper, 'import "lab.io/piece@2.0.0" as other\npub fn second() -> i32 { other.value() }')
    reject(b"conflicting release")
    # A parent step inside one release and a direct .ava submodule are valid.
    put("lab.io/sum@1.0.0/inner/two.ava", "pub fn value() -> i32 { 2 }")
    put(helper, 'import "./inner/../inner/two.ava"\npub fn second() -> i32 { two.value() }')
    source.write_text('import "lab.io/sum@1.0.0/helper.ava" as sum\n'
                      'import "lab.io/piece@1.0.0"\n'
                      'fn main() -> i32 { sum.second() + piece.value() }\n')
    run(*PACKAGE, "fetch", source, root, store)
    assert run(*PACKAGE, "offline", store, "eval", source).strip() == b"42"
    print("release roots, relative boundaries, same-release paths and file submodules passed")


def diagnostics(folder):
    src = folder/"fault.ava"
    src.write_text("fn divide(x: i32) -> i32 { 12 / x }\nfn main() -> i32 { divide(0) }\n")
    binary = folder/"bad"
    run(AVA, "build", src, binary, "--reproducible")
    data = binary.read_bytes()
    site = b"module/0/fault.ava:1:31: runtime error: zero divisor"
    assert site in data and os.fsencode(folder) not in data
    err = native(binary, 1)
    if NATIVE:
        assert site in err and b"module/0/fault.ava:2:" in err, err
    src.write_text("fn main() -> i32 { missing() }\n")
    run(AVA, "check", src, "--reproducible", error=os.fsencode(src))
    return data


def workload(folder, example, source):
    shutil.copytree(ROOT/"examples"/example, folder/example)
    src = folder/example/source
    out = folder/(example + ".bin")
    run(AVA, "build", src, out, "--lib-root", folder/"lib", "--reproducible")
    data = out.read_bytes()
    assert os.fsencode(folder) not in data
    return data


def main(tmp):
    a, b = tmp/"one", tmp/"another checkout"
    for folder in (a, b):
        folder.mkdir()
        shutil.copytree(ROOT/"lib", folder/"lib")
    packages(tmp, a, b)
    spellings(tmp)
    boundaries(tmp)
    assert diagnostics(a) == diagnostics(b)
    for name, source in (("names", "tokens.ava"), ("deps", "main.ava")):
        data = workload(a, name, source)
        assert data == workload(b, name, source)
        print(name, "identical across roots", len(data))
    print("PASS offline packages and reproducible diagnostics", "native" if NATIVE else "host")


if __name__ == "__main__":
    os.environ["AVA"] = str(AVA)
    with tempfile.TemporaryDirectory() as temp:
        main(Path(temp).resolve())
