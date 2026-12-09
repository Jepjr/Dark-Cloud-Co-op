"""snapregions.py: the snapshot's state set for one build (port/src/coop/snapshot_state.cpp reads it).

  py -3 -I snapregions.py <build>\\darkcloud.map --allow snapshot-allow.txt [--cxxfilt llvm-cxxfilt.exe] [-o <build>\\darkcloud.snapregions]

Reads lld's link map (DC_FIXED_LAYOUT links with -Wl,-Map) and writes one line a global, "ps2|port <offset hex>
<size hex> <name>": every global of the dc_ps2 objects (the decomp's) in the writable output sections, and the port
globals the allow list names. With -fdata-sections each global is one input section, so its size is exact.

The allow list: one pattern a line, fnmatch against the demangled name ("sym:" may be left out), or "obj:<glob>"
against the object's path (every global of that object), and "!" before either to take globals back out. The last rule
that matches a global decides. A demangled name matches as the demangler writes it ("(anonymous namespace)"), with its
spaces as "_" (as the region file writes it), or bare: without "dc::<ns>::" and "(anonymous namespace)::" (repin, Chronicle
9418a550's namespaces). Lines from "#" on are comments.

coop-offthread (2026-11-09, the shared-state review's option 4): a dc_ps2 global is in the set unless a "!" rule takes it out,
written "!ps2:<name>" (a ps2: rule is asked of dc_ps2 globals alone, and other rules never are). Menu state is not world state: the battle menu's working
globals leave the set this way, so a join or a state file no longer gives a copy another copy's menu.

--src DIR (coop-stateload, 2026-10-29): the port globals of the set that are a test switch cached in a function-local static
(a "static ... name = TestEnv...(" line in DIR's .cpp files, matched by function and name against "<function>()::name") are listed and
fail the run: each copy keeps its own test settings, so a state set taken by a run with other settings (a state fixture,
a catch-up join between copies set up differently) must not carry them. Take each back out with "!" in the allow list.

Prints "snapregions: ps2 N globals B bytes, port N globals B bytes, M allow patterns matched nothing" last. Exit 0
when it wrote the file, 2 when not.

coop-samerules: a pattern that matches nothing fails the run too: a global renamed or folded into another (g_stand into g_stands, 11-24)
left the state set without a word but this line, and a snapshot joiner parted from the host; a stale "!" line hides the same mistake.
DCO_SNAPREGIONS_UNMATCHED_OK=1 (the twin): warn only, as before.
"""

import argparse
import contextlib
import fnmatch
import os
import re
import subprocess
import sys

PART = re.compile(r'^\s*#\s*include\s+"coop/([\w.]+\.ipp)"')


def expanded_lines(path):
    """v0.4 item 10 part 5: a .cpp's lines with each #included coop/*.ipp part's lines in its place (one translation unit: its statics are
    the .cpp's; an .ipp is never compiled alone)."""
    with open(path, 'r', errors='replace') as f:
        for line in f:
            m = PART.match(line)
            if m:
                yield from expanded_lines(os.path.join(os.path.dirname(path), m.group(1)))
            else:
                yield line if line.endswith('\n') else line + '\n'

IMAGE_BASE = 0x140000000
WRITABLE = ('.data', '.bss')
LINE = re.compile(r'^([0-9a-fA-F]+)\s+([0-9a-fA-F]+)\s+(\d+)(\s+)(\S.*)$')
INPUT = re.compile(r'^(.*):\((\.[^)]*)\)$')


def read_map(path):
    """Yields (output section, object path, input section, rva, size, [symbols]) for each input section."""
    out_section = None
    current = None
    depths = []
    with open(path, 'r', errors='replace') as f:
        for raw in f:
            m = LINE.match(raw.rstrip('\r\n'))
            if not m:
                continue
            address, size, _, spaces, rest = int(m.group(1), 16), int(m.group(2), 16), m.group(3), len(m.group(4)), m.group(5)
            if address >= IMAGE_BASE:
                address -= IMAGE_BASE
            if spaces not in depths:
                depths.append(spaces)
                depths.sort()
            depth = depths.index(spaces)
            got = INPUT.match(rest)
            if got:
                if current:
                    yield current
                current = [out_section, got.group(1), got.group(2), address, size, []]
            elif depth == 0 or (rest.startswith('.') and current is None):
                if current:
                    yield current
                    current = None
                out_section = rest.split()[0]
            elif current is not None:
                current[5].append(rest.strip())
    if current:
        yield current


def demangle(names, cxxfilt):
    if not cxxfilt or not names:
        return {n: n for n in names}
    out = subprocess.run([cxxfilt], input='\n'.join(names), capture_output=True, text=True, errors='replace').stdout.splitlines()
    if len(out) != len(names):
        return {n: n for n in names}
    return dict(zip(names, out))


def bare(name):
    """A demangled name without the port's namespaces: "dc::game::(anonymous namespace)::MenuMes" -> "MenuMes" (repin,
    Chronicle 9418a550 put the game in dc::game and many of its globals in anonymous namespaces; a rule names the global
    as the game does, so it keeps matching wherever upstream moves it)."""
    name = re.sub(r'(?:(?<![A-Za-z0-9])dc::\w+::|\(anonymous namespace\)::)', '', name)  # also inside a signature: "_dc::game::CTexture*"
    return re.sub(r' \(\.\d+\)$', '', name)  # a piece of a global the optimizer split ("EdCur (.0)"): the global's rules


def read_allow(path):
    rules = []
    with open(path, 'r') as f:
        for line in f:
            line = line.split('#', 1)[0].strip()
            if not line:
                continue
            negate = line.startswith('!')
            if negate:
                line = line[1:].strip()
            kind, pattern = next(((k, line[len(k) + 1:]) for k in ('obj', 'ps2', 'locals', 'sym') if line.startswith(k + ':')), ('sym', line))
            rules.append({'negate': negate, 'kind': kind, 'pattern': pattern, 'hits': 0})
    return rules


DEV_ONLY = set()   # (file, name) registrations under #ifdef DCO_QA_STAMP (debug\build\dev-include.cmake defines it; a published build has no such static)


def read_registry(src):
    """R2 (src/coop/coop_state.hpp): the co-op statics' classes, from the COOP_SHARED(x) / COOP_SHARED_SUM(x, fn) / COOP_CARRIED(x, "block", why) /
    COOP_LOCAL(x, why) / COOP_CONST(x, why) lines of <src>/coop/*.cpp: {(file, name): 'shared' | 'carried' | 'local' | 'const'},
    and each carried static's block name, {(file, name): block}, with the COOP_STATE("block", ...) names: a set."""
    reg, by, blocks, d = {}, {}, set(), os.path.join(src, 'coop')
    for name in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        if name.endswith('.cpp'):
            with contextlib.nullcontext(expanded_lines(os.path.join(d, name))) as f:
                ifs = []   # the #if lines this line is inside: a registration under #ifdef DCO_QA_STAMP is the dev build's alone
                for line in f:
                    if re.match(r'\s*#\s*if', line): ifs.append('DCO_QA_STAMP' in line)
                    elif re.match(r'\s*#\s*endif', line) and ifs: ifs.pop()
                    m = re.match(r'\s*COOP_(SHARED|SHARED_SUM|SHARED_UNSUMMED|CARRIED|LOCAL|CONST)\(\s*(\w+)(?:\s*,\s*"([^"]*)")?', line)
                    if m:  # (COOP_SHARED_SUM: shared, the checksum reading it through its function)
                        reg[(name, m.group(2))] = 'shared' if m.group(1) in ('SHARED_SUM', 'SHARED_UNSUMMED') else m.group(1).lower()
                        if any(ifs): DEV_ONLY.add((name, m.group(2)))
                        if m.group(1) == 'CARRIED':
                            by[(name, m.group(2))] = m.group(3)
                    m = re.match(r'\s*COOP_STEP\(\s*\w+\s*,\s*\w+\s*,\s*(\w+)\s*\)', line)
                    if m:  # (coop-v04-steps: a step's registration object, COOP_CONST in the macro: coop_steps.hpp)
                        reg[(name, 'coop_step_' + m.group(1))] = 'const'
                    blocks.update(re.findall(r'COOP_STATE\(\s*"([^"]+)"', line))
    return reg, by, blocks


# Game classes read and found plain data (no pointer, no constructor leaving a field unset): CGamePad (gamepad.hpp: ints and pad bytes).
SAFE_GAME_CLASSES = ('CGamePad',)


def raw_pointer_members(src, macro='COOP_SHARED', keyed=False):
    """R2 5d (Jep 11-28): the COOP_SHARED(x) blocks (summed as raw bytes) whose type, a struct of src/coop, holds a pointer-typed member
    (its own or a member struct's): an address is each copy's own (a heap object), a build's (a code or arena address) or set by one
    copy's own load, never the meaning the copies share (g_span_*, g_door_exts, a CCharacter* parted copies on 11-28). Sum its
    meaning (COOP_SHARED_SUM: an offset, an index, an identity) or make it LOCAL. A top-level pointer is refused at compile time."""
    d = os.path.join(src, 'coop')
    texts = {}
    for name in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        if name.endswith(('.cpp', '.hpp')):
            texts[name] = re.sub(r'//[^\n]*', '', ''.join(expanded_lines(os.path.join(d, name))))
    every = '\n'.join(texts.values())

    def body(file, struct):  # (its definition in that file first, else any)
        for text in (texts.get(file, ''), every):
            m = re.search(r'\bstruct\s+' + struct + r'\s*(?::[^{;]*)?\{', text)
            if m:
                i, depth = m.end(), 1
                while depth and i < len(text):
                    depth += {'{': 1, '}': -1}.get(text[i], 0)
                    i += 1
                return text[m.end():i - 1]
        return None

    def pointers(file, struct, seen):
        b = body(file, struct)
        if b is None or struct in seen:
            return []
        out = []
        for stmt in b.split(';'):
            s = stmt.strip()
            if keyed and re.match(r'^(?:alignas\(\d+\)\s+)?(?:unsigned\s+)?char\s+\w+\s*\[', s):
                out.append(f'{struct}: {" ".join(s.split())[:80]} (bytes)')   # (coop-heapstatics2: a ClsMes, a camera, a swapped block)
                continue
            if '(' in s.split('=')[0] and not re.search(r'\(\s*\*', s):
                continue  # (a member function)
            if re.search(r'\*\s*\w+\s*(\[[^\]]*\])*\s*(=.*)?$', s, re.S) or re.search(r'\(\s*\*\s*\w+', s):
                out.append(f'{struct}: {" ".join(s.split())[:80]}')
            elif re.match(r'^(?:const\s+)?C[A-Z]\w*(?:<[^>]*>)?\s+\w', s) and not re.match(r'^(?:const\s+)?(?:' + '|'.join(SAFE_GAME_CLASSES) + r')\b', s):
                # (a game class by value: CDataAlloc2's base, CRunScript's result: pointers, and fields its constructor leaves unset)
                out.append(f'{struct}: {" ".join(s.split())[:80]} (a game class)')
            else:
                m = re.match(r'^(?:const\s+)?([A-Z]\w*)\s+\w+', s)
                if m:
                    out += pointers(file, m.group(1), seen | {struct})
        return out

    found = []
    for file, text in texts.items():
        for m in re.finditer(r'^\s*' + macro + r'\((\w+)[,)]', text, re.M):
            var = m.group(1)
            decl = re.search(r'^\s*(?:static\s+|alignas\(\d+\)\s+)*(?:const\s+)?([A-Z]\w*)(<[^>]*>)?\s+' + var + r'\b', text, re.M)
            end = None if decl or not keyed else re.search(r'\}\s*' + var + r'\s*(?:\[[^\]]*\])?\s*;', text)
            if end:   # ("struct Name { ... } var;": the last struct opened before it)
                decl = ([None] + list(re.finditer(r'\bstruct\s+([A-Z]\w*)\s*\{', text[:end.start()])))[-1]
            if decl and re.match(r'C[A-Z]', decl.group(1)):
                found.append(f'{file}:{var} {decl.group(1)}' if keyed else f'{file}:{var}: a game class by value ({decl.group(1)})')
            elif decl:
                for p in pointers(file, decl.group(1), frozenset()):
                    struct, stmt = p.split(': ', 1)
                    bytes_of = stmt.endswith(' (bytes)')
                    stmt = re.sub(r' \((?:a game class|bytes)\)?.*$', '', stmt) if not stmt.startswith('alignas') else re.sub(r' \(bytes\)$', '', stmt)
                    field = re.search(r'(?<!alignas)\(\s*\*\s*(\w+)', stmt) or re.search(r'(\w+)\s*(?:\[[^\]]*\])*\s*(?:=.*|\{.*\})?$', stmt)
                    name = (field.group(1) if field else stmt) + ('[]' if bytes_of else '')   # ([]: bytes that may hold an object)
                    found.append(f'{file}:{var} {struct}.{name}' if keyed else f'{file}:{var}: {p}')
    return found


def carried_pointer_members(src, allow_path):
    """coop-heapstatics2 (12-09): every pointer field (or a game class's bytes: a ClsMes, a camera) of a COOP_CARRIED static's type is
    named in carried-pointers.txt with why it is alike on every copy (an address in the image or in an arena the state set carries) or
    why the block's take and put leave it each copy's own (a record carried by its fields). A block carried as its bytes (an extra)
    hands the taker the sender's address: one in the sender's heap or a copy-local object parts the copies (desync E's class, by
    pointer). Returns the refusals."""
    found = set(raw_pointer_members(src, 'COOP_CARRIED', keyed=True))
    # (a summed block's typed pointers are the dev build's address check's (coop_state.cpp AddrCheck); bytes that may hold an object it
    # cannot see: a fishing record's window, a ClsMes, here)
    found |= {k for k in raw_pointer_members(src, 'COOP_SHARED_SUM', keyed=True) if k.endswith('[]')}
    listed = {}
    if os.path.exists(allow_path):
        with open(allow_path, 'r', encoding='utf-8') as f:
            for line in f:
                key, _, why = line.partition('#')
                if key.strip():
                    listed[' '.join(key.split())] = why.strip()
    out = [f'{k}: a pointer (or a game class\'s bytes) in a carried block: name it in build\\carried-pointers.txt with why its address is '
           f'alike on every copy (the image or a carried arena) or stays each copy\'s own; else carry its meaning (an index, an id)'
           for k in sorted(found - set(listed))]
    out += [f'carried-pointers.txt names {k}, which no carried block holds: delete the line' for k in sorted(set(listed) - found)]
    out += [f'carried-pointers.txt: {k} says no why (after "#")' for k in sorted(k for k, w in listed.items() if k in found and not w)]
    return out


def coop_static(norm, label):
    """A co-op module's namespace-scope static as the registry names it, (file, name), or None (another object, a function's
    static, a guard variable, a registration's own object). A piece of a global the optimizer split ("g_moon (.0)") is its global."""
    m = re.search(r'/src/coop/([^/]+\.cpp)\.obj$', norm)
    if not m or label.startswith('guard_variable') or 'coop_state_reg_' in label or ')::' in label.replace('(anonymous_namespace)', ''):
        return None
    return m.group(1), re.sub(r'_\(\.\d+\)$', '', label).split('::')[-1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('map')
    parser.add_argument('--allow', required=True)
    parser.add_argument('--cxxfilt', default='')
    parser.add_argument('-o', '--out', default='')
    parser.add_argument('--src', default='')
    args = parser.parse_args()
    out_path = args.out or os.path.splitext(args.map)[0] + '.snapregions'

    sections = [s for s in read_map(args.map) if s[0] and s[0].split('$')[0] in WRITABLE and s[4] > 0]
    if not sections:
        print(f'snapregions: no writable input sections in {args.map} (not an lld map?)')
        return 2
    names = sorted({sym for s in sections for sym in s[5]})
    plain = demangle(names, args.cxxfilt)
    rules = read_allow(args.allow)
    registry, carried_by, block_names = read_registry(args.src) if args.src else ({}, {}, set())
    baseline_path = os.path.join(os.path.dirname(os.path.abspath(args.allow)), 'statelint-baseline.txt')
    baseline = set()
    if os.path.exists(baseline_path):
        with open(baseline_path, 'r') as f:
            baseline = {l.split('#', 1)[0].strip() for l in f} - {''}
    seen, by_allow, unclassified = set(), set(), set()
    guards = set()   # coop-desynce: every function static of the game's and the port's code made at its first use (its guard variable's label)

    ps2, port = [], []
    port_obj = {}   # (coop-heapstatics: a port global's object, for its destructor's)
    for out_section, obj, in_section, rva, size, symbols in sections:
        norm = obj.replace('\\', '/')
        label = plain.get(symbols[0], symbols[0]) if symbols else in_section
        label = re.sub(r'\s+', '_', label)
        if label.startswith('guard_variable_for_') and ('/dc_ps2.dir/' in norm or '/dc_port.dir/' in norm):
            guards.add(label[len('guard_variable_for_'):])
        def hit(rule):
            if rule['kind'] in ('obj', 'locals'):   # (locals: that object's function-local statics alone)
                if rule['kind'] == 'locals' and ')::' not in label.replace('(anonymous_namespace)', ''):
                    return False
                return fnmatch.fnmatch(norm, rule['pattern']) or fnmatch.fnmatch(norm, '*/' + rule['pattern'])
            def forms(s):
                p = plain.get(s, s)
                return (p, re.sub(r'\s+', '_', p), bare(p), re.sub(r'\s+', '_', bare(p)), s)
            return any(fnmatch.fnmatchcase(f, rule['pattern']) for s in symbols for f in forms(s))

        if '/dc_ps2.dir/' in norm:
            # (coop-offthread: in unless the last "!" rule naming it takes it out; only "!" rules are asked)
            wanted = True
            for rule in rules:
                if rule['negate'] and rule['kind'] == 'ps2' and hit(rule):
                    rule['hits'] += 1
                    wanted = False
            if wanted:
                ps2.append((rva, size, label))
            continue
        if '/dc_port.dir/' not in norm:
            continue  # dc_host (Kazarov), the CRT and libraries: never game state
        wanted = False
        for rule in rules:
            if rule['kind'] != 'ps2' and hit(rule):
                rule['hits'] += 1
                wanted = not rule['negate']
        # R2: a co-op namespace-scope static goes by its registration alone (the lint below: one, or the baseline)
        if (key := coop_static(norm, label)) is not None and args.src:
            cls = registry.get(key)
            seen.add(key)
            if cls is None and wanted:
                by_allow.add(key)
            elif cls is None and f'{key[0]}:{key[1]}' not in baseline:
                unclassified.add(key)
            wanted = cls == 'shared'
        if wanted:
            port.append((rva, size, label))
            port_obj[label] = norm

    with open(out_path, 'w', newline='\n') as f:
        f.write(f'# snapregions.py from {os.path.basename(args.map)}: kind offset size name\n')
        for kind, entries in (('ps2', ps2), ('port', port)):
            for rva, size, label in sorted(entries):
                f.write(f'{kind} {rva:x} {size:x} {label}\n')

    unmatched = [r for r in rules if r['hits'] == 0]
    for rule in unmatched:
        print(f'  allow pattern matched nothing: {"!" if rule["negate"] else ""}{rule["kind"]}:{rule["pattern"]}')
    lost = unmatched if os.environ.get('DCO_SNAPREGIONS_UNMATCHED_OK') != '1' else []
    for rule in lost:
        print(f'  REFUSED: the allow line {"!" if rule["negate"] else ""}{rule["kind"]}:{rule["pattern"]} matches no global: a renamed, folded '
              f'or removed global (name it again, or delete the line if the global is gone)')
    switches = []
    if args.src:
        cached = set()   # (function, static) pairs: the function is the last "name(...) {" line at column 0 before it
        for root, _, files in os.walk(args.src):
            for name in files:
                if name.endswith('.cpp'):
                    with contextlib.nullcontext(expanded_lines(os.path.join(root, name))) as src:
                        fn = ''
                        for line in src:
                            m = re.match(r'^[A-Za-z_][\w:<>,*& ]*?\b(\w+)\s*\([^;]*\)\s*(?:const\s*)?\{', line)
                            if m: fn = m.group(1)
                            # (repin, Chronicle 9418a550: the game's own switches read EnvIs / std::getenv, and sit in dc_ps2)
                            m = re.search(r'static\s+(?:const\s+)?[\w:<>]+\s*\*?\s*(\w+)\s*=\s*(?:TestEnv\w*|EnvIs|std::getenv|getenv)\(', line)
                            if m and fn: cached.add((fn, m.group(1)))
        switches = [label for _, _, label in ps2 + port
                    if (m := re.search(r'(\w+)\([^()]*(?:\([^()]*\)[^()]*)*\)::(\w+)$', label)) and (m.group(1), m.group(2)) in cached]
        for label in switches:
            print(f'  test switch in the state set (take it out with "!" in the allow list): {label}')
    # R2's lint: every co-op namespace-scope static has a class (coop_state.hpp) or a baseline line; the baseline only shrinks.
    refused = []
    if args.src:
        names = lambda keys: sorted(f'{f}:{n}' for f, n in keys)
        refused += [f'the co-op static {k} is in no class: add COOP_SHARED({k.split(":")[1]}) or COOP_LOCAL/COOP_CONST({k.split(":")[1]}, "why") '
                    f'beside it (src/coop/coop_state.hpp)' for k in names(unclassified)]
        refused += [f'the co-op static {k} is in the state set by the allow list: register it (COOP_SHARED beside it) and drop the line' for k in names(by_allow)]
        refused += [f'{f}:{n} is carried by "{b}", which no COOP_STATE("{b}", ...) registers' for (f, n), b in sorted(carried_by.items()) if b not in block_names]
        refused += [f'{k}: registered but no static of that name in that file (renamed? the line goes with it)' for k in names(set(registry) - seen - DEV_ONLY)]   # (DEV_ONLY: not in a published build's link)
        refused += [f'{p}: a pointer in a block summed as raw bytes (R2 5d): sum its meaning (COOP_SHARED_SUM) or make it LOCAL'
                    for p in raw_pointer_members(args.src)]
        refused += carried_pointer_members(args.src, os.path.join(os.path.dirname(os.path.abspath(args.allow)), 'carried-pointers.txt'))
        refused += [f'statelint-baseline.txt names {k}, which is {"registered" if tuple(k.split(":", 1)) in registry else "gone"}: delete the line'
                    for k in sorted(baseline) if tuple(k.split(':', 1)) in registry or tuple(k.split(':', 1)) not in seen]
        if os.environ.get('DCO_STATELINT_WRITE') == '1':   # (a baseline made again: every co-op static seen with no class, one a line)
            with open(baseline_path, 'w', newline='\n') as f:
                f.write('# R2 (src/coop/coop_state.hpp): co-op namespace-scope statics not yet classified, "<file>:<name>"; this list only shrinks\n')
                f.writelines(f'{k}\n' for k in names(k for k in seen if k not in registry))
            refused = []
        for line in refused:
            print(f'  REFUSED: {line}')
        print(f'statelint: {len(registry)} co-op statics classed ({sum(v == "shared" for v in registry.values())} shared, {sum(v == "carried" for v in registry.values())} carried), '
              f'{len(baseline)} in the baseline, {len(refused)} refused')
    # coop-snapguard (12-03): a dc_ps2 global in the set with an exit-time destructor (the link map's __dtor_) owns heap memory: its
    # bytes are this process's pointers, so a state set loaded into another copy frees the taker's (a crash at exit, or worse in
    # play). The game's cameras are the known exception (defaulted virtual destructors, no heap member). Take each other out with
    # "!ps2:" in the allow list (block 1 above), or give it a handler.
    with open(args.map, 'r', errors='replace') as f:
        mangled = sorted(set(re.findall(r'\b__dtor_(_Z\w+)', f.read())))
    owners = {re.sub(r'\s+', '_', p) for p in demangle(mangled, args.cxxfilt).values()}
    heap = [label for _, _, label in ps2 if re.sub(r'_\(\.\d+\)$', '', label) in owners and not re.search(r'Camera(__\d+)?$', label)]
    for label in heap:
        print(f'  REFUSED: {label} owns heap memory (an exit-time destructor): take it out with "!ps2:" in the allow list')
    # coop-heapstatics (12-09): the port's globals the same (a std::string, vector or map of port\src, a recipe's or src\coop's, taken in by an
    # allow line or a COOP_SHARED line): its bytes are this process's heap pointers (ReloadPlayerWeapon's vectors, desync E). No exception here.
    # (by its object too: two files' anonymous-namespace statics of one name share a mangled name, coop_townmenu's and coop_georama_own's g_owns)
    with open(args.map, 'r', errors='replace') as f:
        dtors = re.findall(r'^\s*[0-9a-fA-F]+\s+[0-9a-fA-F]+\s+\d+\s+(\S+\.obj):\(\.text\$__dtor_(_Z\w+)\)', f.read(), re.M)
    plain_dtors = demangle(sorted({m for _, m in dtors}), args.cxxfilt)
    port_owners = {(o.replace('\\', '/'), re.sub(r'\s+', '_', plain_dtors[m])) for o, m in dtors}
    port_heap = [label for _, _, label in port if (port_obj[label], re.sub(r'_\(\.\d+\)$', '', label)) in port_owners]
    for label in port_heap:
        print(f'  REFUSED: {label} owns heap memory (an exit-time destructor): take it out with "!" in the allow list (or COOP_LOCAL), '
              f'or carry its meaning in a block of plain data')
    heap += port_heap
    # coop-desynce (12-07, #311's desync E): a function static made at its first use (a guard variable beside it) carried as bytes without its
    # guard: a taker that had made it kept its own "made" and took the sender's value, maybe never made (EntranceSpotFor's probe: zeros, a
    # walker in the lead's steps on one copy). Carry both (the game's own statics are) or neither: take it out with "!" in the allow list.
    carried = {label for _, _, label in ps2 + port}
    unguarded = sorted(label for label in carried if label in guards and f'guard_variable_for_{label}' not in carried)
    for label in unguarded:
        print(f'  REFUSED: {label} is made at its first use and carried without its guard variable: take it out with "!" in the allow list, '
              f'or make it a namespace-scope static with its class')
    print(f'snapregions: ps2 {len(ps2)} globals {sum(e[1] for e in ps2)} bytes, port {len(port)} globals {sum(e[1] for e in port)} bytes, '
          f'{len(unmatched)} allow patterns matched nothing, {len(switches)} test switches in the set, to {out_path}')
    return 2 if switches or lost or refused or heap or unguarded else 0


if __name__ == '__main__':
    sys.exit(main())
