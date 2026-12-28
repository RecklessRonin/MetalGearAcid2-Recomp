"""Keep one copy of the functions that the stage modules have in common.

Every stage is linked with the same library code, at addresses of its own. The code generator
writes each copy out in full. Here the copies whose text only differs in addresses and other
constants become one function, which takes those constants from a table. Nothing else is changed:
expand() turns a shared function back into the generated text, and the check of the code in
memory before each function stays exact.
"""

from concurrent.futures import ProcessPoolExecutor
import hashlib
from pathlib import Path
import re

SHARED = "mga2_stage_shared"
CHUNK_SIZE = 1_000_000
CALL = 0x0C000000
FUNCTION = re.compile(r"^void (\w+)\(CpuState \*s\) \{\n(.*?)^\}\n", re.M | re.S)
IMPORT = re.compile(
    r"^void \w+\(CpuState \*s\) \{  /\* import: .*?^\}\n", re.M | re.S
)
GUARD = re.compile(
    r"^    if \(MEM_R32\(0x([0-9a-f]{8})u\) != 0x([0-9a-f]{8})u\) _code_matches = 0;\n"
    r"|^    if \(\(MEM_R32\(0x([0-9a-f]{8})u\) >> 26\) != 0x03u\) _code_matches = 0;\n",
    re.M,
)
CHECK = re.compile(
    r"^    if \(!_code_matches\) \{ (?:SR_GPR_SYNC\(.*?\)|\(\(void\)0\)); sr_disable_native_function\((\w+)\); "
    r'SR_INTERPRET_TAIL\(s, 0x([0-9a-f]{8})u, "(\w+)"\); \}\n',
    re.M,
)
TRACE = re.compile(r"(SR_(?:DIRECT_)?TRACE_BEGIN\(s, )(0x[0-9a-f]+u), 0x[0-9a-f]+u\)")
START = "    SR_YIELD(s);\n"
FLAG = "    int _code_matches = 1;\n"


def _split(prefix, name, text):
    """Take one generated function apart into its template, values, callees and code."""
    entry = int(name[-8:], 16)
    if not text.startswith(START) or text.count(FLAG) != 1:
        raise ValueError(f"unexpected start of {name}")
    checks = CHECK.findall(text)
    if checks != [(name, name[-8:], prefix)]:
        raise ValueError(f"unexpected code check in {name}")
    words = [
        (int(call or address, 16), CALL if call else int(word, 16))
        for address, word, call in GUARD.findall(text)
    ]
    body = CHECK.sub("", GUARD.sub("", text[len(START):].replace(FLAG, "")))
    body = TRACE.sub(r"\1\2, MEM_R32(\2))", body)
    if "_code_matches" in body or '"' in body or "case " in body or "static " in body:
        raise ValueError(f"{name} has code that cannot be shared")

    values, callees, labels = [], [], {}

    def abstract(match):
        token = match[0]
        if token.startswith("L_"):
            return labels.setdefault(token, f"L_{len(labels)}")
        if token.startswith("0x"):
            values.append(int(token[:-1], 16))
            return "\1"
        callees.append(token)
        return "\2"

    template = re.sub(
        rf"\b0x[0-9a-f]+u\b|\bL_[0-9a-f]{{8}}\b|\b{prefix}_f_[0-9a-f]{{8}}\b", abstract, body
    )
    if prefix in template:
        raise ValueError(f"{name} refers to its module in an unknown way")
    runs = []
    for address, _ in words:
        if runs and runs[-1][0] + 4 * runs[-1][1] == address - entry:
            runs[-1][1] += 1
        else:
            runs.append([address - entry, 1])
    runs = tuple(value for run in runs for value in run)
    return entry, template, values, callees, runs, words


def _read_module(task):
    """Read a module's functions; the templates go to files, as most are seen many times."""
    directory, prefix, templates = task
    functions, image, imports = [], {}, []
    for chunk in sorted(directory.glob(f"{prefix}_recomp_[0-9][0-9][0-9].c")):
        text = chunk.read_text(encoding="utf-8")
        imports.extend(IMPORT.findall(text))
        text = IMPORT.sub("", text)
        rest = FUNCTION.sub("", text)
        if "{" in rest or ";" in rest:
            raise ValueError(f"unexpected text in {chunk}")
        for name, body in FUNCTION.findall(text):
            entry, template, values, callees, runs, words = _split(prefix, name, body)
            for address, word in words:
                if image.setdefault(address, word) != word:
                    raise ValueError(f"{prefix} has two versions of {address:#x}")
            key = hashlib.sha256(repr((template, runs)).encode()).hexdigest()
            try:                # nothing reads them until every module is done
                with (templates / key).open("x", encoding="utf-8", newline="\n") as stream:
                    stream.write(template)
            except FileExistsError:
                pass
            functions.append((name, entry, key, values, callees, runs))
    return prefix, functions, image, imports


def fill(template, values, callees):
    """Put constants and callees into a template, in order."""
    values, callees = iter(values), iter(callees)
    return re.sub("[\1\2]", lambda m: next(values if m[0] == "\1" else callees), template)


def _columns(uses):
    """Choose how each constant of a function is written, given all its uses.

    Returns the expressions, and for each use its own values and callees.
    """
    entries = [use[1] for use in uses]
    expressions, table, slots = [], [], {}
    for column in zip(*(use[3] for use in uses)):
        if len(set(column)) == 1:
            expressions.append(f"0x{column[0]:08x}u")
            continue
        distances = {value - entry & 0xFFFFFFFF for value, entry in zip(column, entries)}
        if len(distances) == 1:
            expressions.append(f"(c->at + 0x{distances.pop():x}u)")
            continue
        if column not in slots:
            slots[column] = len(table)
            table.append(column)
        expressions.append(f"c->k[{slots[column]}]")
    functions, called, places = [], [], {}
    for column in zip(*(use[4] for use in uses)):
        if column not in places:
            places[column] = len(called)
            called.append(column)
        functions.append(f"c->f[{places[column]}]")
    return (
        expressions,
        functions,
        [tuple(column[i] for column in table) for i in range(len(uses))],
        [tuple(column[i] for column in called) for i in range(len(uses))],
    )


def expand(template, expressions, functions, entry, values, callees):
    """The constants and callees of one use, as its shared function reads them."""
    def value(expression):
        if expression.startswith("0x"):
            return int(expression[:-1], 16)
        if expression.startswith("(c->at"):
            return entry + int(expression[9:-2], 16) & 0xFFFFFFFF
        return values[int(expression[5:-1])]

    return (
        [value(expression) for expression in expressions],
        [callees[int(function[5:-1])] for function in functions],
    )


class _Table:
    """A C array in which equal rows are kept once."""

    def __init__(self):
        self.items, self.places = [], {}

    def add(self, row):
        if not row:
            return 0
        if row not in self.places:
            self.places[row] = len(self.items)
            self.items.extend(row)
        return self.places[row]

    def text(self, kind, name, show):
        lines, items = [], [show(item) for item in self.items] or [show(0)]
        for start in range(0, len(items), 10):
            lines.append("    " + ", ".join(items[start:start + 10]) + ",\n")
        return f"static const {kind} {name}[] = {{\n{''.join(lines)}}};\n"


def _write_chunks(directory, stem, head, parts):
    chunks, size = [[]], 0
    for part in parts:
        if size and size + len(part) > CHUNK_SIZE:
            chunks.append([])
            size = 0
        chunks[-1].append(part)
        size += len(part)
    if len(chunks) > 1000:
        raise ValueError(f"too many chunks for {stem}")
    for index, chunk in enumerate(chunks):
        path = directory / f"{stem}_recomp_{index:03}.c"
        path.write_text(head + "\n".join(chunk), encoding="utf-8", newline="\n")


def _shared_header(text, prefix):
    """A module's header without its own functions."""
    text = re.sub(rf"^(?:void|extern|int) .*\b{prefix}_.*;.*\n", "", text, flags=re.M)
    text = text.replace(prefix.upper(), SHARED.upper())
    if prefix in text:
        raise ValueError("cannot separate the module header")
    return text


def share(modules_dir, prefixes, temporary, workers=None):
    """Rewrite the generated stage modules in place. Returns the shared module's name."""
    templates = Path(temporary) / "templates"
    templates.mkdir()
    tasks = [(modules_dir / prefix, prefix, templates) for prefix in prefixes]
    with ProcessPoolExecutor(max_workers=workers) as pool:
        modules = list(pool.map(_read_module, tasks))

    groups = {}
    for prefix, functions, _, _ in modules:
        for function in functions:
            groups.setdefault(function[2], []).append(function)

    headers = {
        _shared_header(
            (modules_dir / prefix / f"{prefix}_recomp.h").read_text(encoding="utf-8"), prefix
        )
        for prefix in prefixes
    }
    if len(headers) != 1:
        raise ValueError("the stage modules' headers differ")

    shared, uses = [], {}
    for number, (key, group) in enumerate(groups.items()):
        template = (templates / key).read_text(encoding="utf-8")
        expressions, functions, values, callees = _columns(group)
        for index, use in enumerate(group):
            if expand(template, expressions, functions, use[1], values[index], callees[index]) != (
                use[3], use[4]
            ):
                raise ValueError(f"{use[0]} was not shared correctly")
        body = fill(template, expressions, functions)
        if len(group) == 1:
            name = group[0][0]
            uses[name] = (None, body, (), callees[0])
            continue
        target = f"{SHARED}_{number}"
        shared.append(f"void {target}(CpuState *s, const StageCode *c) {{\n{body}}}\n")
        for index, use in enumerate(group):
            uses[use[0]] = (target, None, values[index], callees[index])

    directory = modules_dir / SHARED
    directory.mkdir()
    include = '#include "stage_code.h"\n'
    (directory / f"{SHARED}_recomp.h").write_text(
        headers.pop(), encoding="utf-8", newline="\n"
    )
    _write_chunks(
        directory, SHARED, f'/* Generated by share_code.py. */\n#include "{SHARED}_recomp.h"\n'
        + include, shared
    )
    (directory / f"{SHARED}_recomp_register.c").write_text(
        "/* Nothing to register: the stage modules use these functions. */\n"
        "typedef int mga2_stage_shared_unused;\n", encoding="utf-8", newline="\n"
    )

    for prefix, functions, image, imports in modules:
        _write_module(modules_dir / prefix, prefix, functions, image, imports, uses, include)
    return SHARED


def _write_module(directory, prefix, functions, image, imports, uses, include):
    base, end = min(image), max(image) + 4
    words, values, callees, runs = _Table(), _Table(), _Table(), _Table()
    words.items = [image.get(address, 0) for address in range(base, end, 4)]
    records, parts, targets = [], list(imports), set()
    for index, (name, entry, _, _, _, own_runs) in enumerate(functions):
        target, body, own_values, own_callees = uses[name]
        records.append(
            f"    {{{name}, &image, k + {values.add(own_values)}, f + {callees.add(own_callees)}, "
            f"runs + {runs.add(own_runs)}, {len(own_runs) // 2}, 0x{entry:08x}u}},\n"
        )
        enter = (
            f"    const StageCode *c = &{prefix}_code[{index}];\n"
            "    if (!mga2_stage_enter(s, c)) "
            f'SR_INTERPRET_TAIL(s, 0x{entry:08x}u, "{prefix}");\n'
        )
        if target:
            targets.add(target)
            body = f"    {target}(s, c);\n"
        else:
            enter += "    (void)c;\n"
        parts.append(f"void {name}(CpuState *s) {{\n{enter}{body}}}\n")
    declarations = "".join(
        f"void {target}(CpuState *s, const StageCode *c);\n" for target in sorted(targets)
    )
    for chunk in directory.glob(f"{prefix}_recomp_[0-9][0-9][0-9].c"):
        chunk.unlink()
    head = f'/* Generated by share_code.py. */\n#include "{prefix}_recomp.h"\n{include}'
    declare = f"extern const StageCode {prefix}_code[];\n"
    _write_chunks(directory, prefix, head + declare + declarations, parts)
    register = directory / f"{prefix}_recomp_register.c"
    register.write_text(
        register.read_text(encoding="utf-8")
        + "\n" + include
        + words.text("uint32_t", "words", lambda word: f"0x{word:x}u")
        + values.text("uint32_t", "k", lambda value: f"0x{value:x}u")
        + callees.text("RecompFn", "f", str)
        + runs.text("int32_t", "runs", str)
        + f'static const StageImage image = {{"{prefix}", 0x{base:08x}u, words}};\n'
        + f"const StageCode {prefix}_code[] = {{\n{''.join(records)}}};\n",
        encoding="utf-8", newline="\n",
    )
