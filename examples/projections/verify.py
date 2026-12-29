"""Perturb one verified IR-to-machine correspondence at a time in a temporary build."""
import os
from pathlib import Path
import subprocess
import tempfile

if not __debug__:
    raise SystemExit("Run with Python assertions enabled. Unset PYTHONOPTIMIZE and omit -O.")

src = Path("ava.c").read_text()
site = "select_machine(compilation, ir, &machine) && verify_machine(compilation, &machine, ir)"
start = "static bool verify_machine(const Compilation"
assert src.count(site) == src.count(start) == 1
src = src.replace(site, "select_machine(compilation, ir, &machine) && change(&machine, ir) && verify_machine(compilation, &machine, ir)")
src = src.replace(start, r'''
static bool change(MachineProgram *m, const IrProgram *ir) {
    const char *mode = getenv("CHANGE");
    if (!strcmp(mode, "unary")) {
        if (ir->function_count < 2 || ir->functions[1].count < 3 ||
            ir->functions[1].instructions[2].opcode != IR_NEG) return false;
        MachineFunction *neg = &m->functions[1];
        m->instructions[neg->starts[2]].second = stack_slot(0);
        return true;
    }
    MachineFunction *fn = &m->functions[0];
    const IrFunction *body = &ir->functions[0];
    if (body->count < 6 || body->instructions[5].opcode != IR_SUB || body->instructions[2].opcode != IR_PROJECT ||
        fn->values[2].first != 2 || fn->values[2].count != 1) return false;
    if (!strcmp(mode, "sibling")) fn->values[2].first--;
    else if (!strcmp(mode, "width")) fn->values[2].count++;
    else if (!strcmp(mode, "copy")) fn->starts[5]++;
    else if (!strcmp(mode, "sum")) fn->values[5].first = 0;
    else {
        size_t i = fn->starts[5], end = fn->starts[6];
        if (end - i != 5 || m->instructions[i+2].opcode != X64_SUB) return false;
        MachineInstruction *code = m->instructions + i;
        if (!strcmp(mode, "left")) code[0].second = code[1].second;
        else if (!strcmp(mode, "right")) code[1].second = code[0].second;
        else if (!strcmp(mode, "register")) code[0].first = code[1].first;
        else if (!strcmp(mode, "reload")) code[3] = code[0];
        else if (!strcmp(mode, "store")) code[4].first = code[0].second;
        else return false;
    }
    return true;
}
''' + start)

with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    (root / "lib").symlink_to(Path("lib").resolve())
    (root / "test.c").write_text(src)
    tool = root / "ava"
    subprocess.run(["cc", "-std=c17", "-Wall", "-Wextra", "-Werror", "-pedantic",
                    "-I.", root / "test.c", "-o", tool], check=True)
    frames = ["sibling", "width", "copy", "sum"]
    for change in frames + ["left", "right", "register", "reload", "store", "unary"]:
        if change == "unary":
            source = ["examples/projections/operands.ava"]
            site = "__ava_1_negate at IR instruction 2"
        else:
            source = ["examples/projections/graph.ava", "--as-library"]
            site = "__ava_0_width at IR instruction 5"
        why = ("invalid frame layout in __ava_0_width" if change in frames else
               "invalid scalar slot transfer in " + site)
        r = subprocess.run([tool, "show", "asm", *source], capture_output=True, text=True,
                           env=dict(os.environ, CHANGE=change))
        assert r.returncode == 1 and why in r.stderr and not r.stdout, (change, r.stderr)
        print(change, r.stderr.strip())
