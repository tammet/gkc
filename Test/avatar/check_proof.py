#!/usr/bin/env python3
"""Check an AVATAR TPTP proof against its input and verify its entailments in E."""

import argparse
from dataclasses import dataclass
import os
from pathlib import Path
import re
import subprocess
import tempfile


TOKEN = re.compile(r"""'(?:\\.|[^'\\])*'|"(?:\\.|[^"\\])*"|[A-Za-z_$][\w$]*|\d+|<=>|=>|!=|\S""")
STATUS = re.compile(r"SZS status (\w+)")
VARIABLE = re.compile(r"[A-Z][A-Za-z0-9_]*$")
SATISFIED = {"Theorem", "Unsatisfiable", "ContradictoryAxioms"}
CLOSED = {"CounterSatisfiable", "Satisfiable"}


@dataclass
class Node:
    kind: str
    name: str
    role: str
    formula: str
    source: str


def fail(message):
    raise ValueError(message)


def is_input(node):
    # the source of an input formula: "input" in the older proof format,
    # file('<file>','<name>') since the TPTP proofs of 2026-12-11
    return node.source == "input" or node.source.startswith("file(")


def name(token):
    token = token.strip()
    if token[:1] == token[-1:] == "'":
        return re.sub(r"\\(.)", r"\1", token[1:-1])
    return token


def fields(text):
    parts = []
    depth = 0
    start = 0
    for m in TOKEN.finditer(text):
        t = m[0]
        if t in ("(", "["):
            depth += 1
        if t in (")", "]"):
            depth -= 1
        if depth < 0:
            fail("unbalanced annotation")
        if t == "," and not depth:
            parts.append(text[start:m.start()].strip())
            start = m.end()
    if depth:
        fail("unbalanced formula or annotation")
    return parts + [text[start:].strip()]


def read_tptp(text, strict=False):
    # Input comments may contain punctuation and TPTP-like statements.
    text = re.sub(r"(?m)^\s*%[^\n]*", "", text)
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    last = 0
    for m in re.finditer(r"(?m)^\s*(fof|cnf|include)\s*\(", text):
        if m.start() < last:
            continue
        if strict and text[last:m.start()].strip():
            fail("unrecognised text in proof")
        depth = 1
        for match in TOKEN.finditer(text, m.end()):
            if match[0] == "(":
                depth += 1
            if match[0] == ")":
                depth -= 1
                if not depth:
                    break
        else:
            fail("unterminated statement")
        end = re.match(r"\s*\.", text[match.end():])
        if not end:
            fail("missing full stop")
        last = match.end()+end.end()
        args = fields(text[m.end():match.start()])
        if m[1] == "include":
            yield Node(m[1], name(args[0]), "", args[1] if len(args) > 1 else "", "")
        else:
            if len(args) < 3 or (strict and len(args) != 4):
                fail("wrong number of formula fields")
            yield Node(m[1], name(args[0]), args[1], args[2], args[3] if len(args) >= 4 else "")
    if strict and text[last:].strip():
        fail("unparsed proof suffix")


def input_nodes(path, tptp, visited=None):
    if visited is None:
        visited = set()
    includes = set(visited)
    if path in includes:
        fail(f"cyclic input include {path}")
    includes.add(path)
    for node in read_tptp(path.read_text()):
        if node.kind == "include":
            sub = path.parent/node.name
            if not sub.is_file():
                sub = tptp/node.name
            selected = set(map(name, fields(node.formula[1:-1]))) if node.formula else None
            yield from (row for row in input_nodes(sub, tptp, includes)
                        if selected is None or row.name in selected)
        else:
            yield node


def tokens(formula):
    return TOKEN.findall(formula)


def symbols(formula):
    return {name(t) for t in tokens(formula) if re.match(r"^[a-z$']", t)}


def variables(formula):
    return {t for t in tokens(formula) if VARIABLE.fullmatch(t)}


def closed(node, negate=False):
    formula = node.formula.strip()
    if node.kind == "cnf":
        vs = sorted(variables(formula))
        if vs:
            formula = f"![{','.join(vs)}]:({formula})"
    return f"~({formula})" if negate else formula


def check_e(parents, conclusion, seconds, *, negate_first=False):
    # Quote GKC's generated symbols as user symbols for E. Preserve identity
    # across a full premise/conclusion obligation.
    def sanitize(formula):
        return re.sub(r"(?<![\w$'])(\$(?:sk|df|gs|gf|subst)\w*)", r"'\1'", formula)
    text = "".join(f"fof(p{i},axiom,{sanitize(closed(p,negate_first and i==0))}).\n"
                   for i,p in enumerate(parents))
    text += f"fof(goal,conjecture,{sanitize(closed(conclusion))}).\n"
    with tempfile.NamedTemporaryFile(mode="w",suffix=".p") as f:
        f.write(text)
        f.flush()
        for flags in (["--auto"], []):
            try:
                res = subprocess.run(["eprover",*flags,"-s",f"--cpu-limit={seconds}",f.name],
                                     text=True,capture_output=True,timeout=seconds+3)
            except subprocess.TimeoutExpired:
                continue
            status = STATUS.search(res.stdout)
            value = status[1] if status else "unknown"
            if value in SATISFIED or not flags:
                return value
    return "unknown"


def check(proof, input_file, tptp, seconds):
    source = proof.read_text(errors="replace")
    interval = re.search(r"^% SZS output start [^\n]*\n(.*?)^% SZS output end ", source, re.M | re.S)
    if not interval:
        fail("proof block absent")
    original = {}
    original_symbols = set()
    for node in input_nodes(input_file, tptp):
        original.setdefault(node.name, []).append(node)
        original_symbols |= symbols(node.formula)
    nodes = {}
    deps = {}
    introduced = set()
    negations = set()  # the nodes made by assume_negation
    todos = []
    skolem_steps = 0
    saw_avatar = False
    for node in read_tptp(interval[1], strict=True):
        if node.kind == "include" or node.name in nodes:
            fail(f"{node.name}: duplicate node or external proof include")
        parents = []
        annotation = re.sub(r"\s+", "", node.source)
        if annotation == "input" or annotation.startswith("file("):
            leaf = node.name
            if annotation.startswith("file("):
                leaf = name(fields(node.source[node.source.index("(")+1:-1])[1])
            options = original.get(leaf, [])
            if not options:
                fail(f"{node.name}: source {leaf} is absent from input")
            if not any(tokens(old.formula) == tokens(node.formula) for old in options):
                if len(options) != 1:
                    fail(f"{node.name}: ambiguous source")
                todos.append((options,node,False))
            if node.role == "conjecture" and not any(o.role == "conjecture" for o in options):
                fail(f"{node.name}: unexpected conjecture role")
        elif annotation.startswith("introduced(definition,") and node.role == "definition":
            extension = re.search(r"new_symbols\(\w+,\[([^\],]+)\]\)",annotation)
            if not extension:
                fail(f"{node.name}: missing fresh symbol")
            new = name(extension[1])
            if new in introduced or new in original_symbols:
                fail(f"{node.name}: duplicate or non-fresh definition")
            if new not in symbols(node.formula):
                fail(f"{node.name}: definition does not contain its symbol")
            if new.startswith("gkc_avatar_"):
                match = re.fullmatch(r"\(\s*(\w+)\s*<=>\s*(.*?)\)",node.formula,re.S)
                if not match or match[1] != new or new in symbols(match[2]):
                    fail(f"{node.name}: malformed component definition")
                rhs = match[2]
                quant = re.match(r"\(\s*!\s*\[([^\]]*)\]\s*:",rhs)
                bound = set(map(str.strip,quant[1].split(","))) if quant else set()
                if bound != variables(rhs) or any(t.startswith("gkc_avatar_") for t in symbols(rhs)):
                    fail(f"{node.name}: unbound variable or component dependency in definition")
                saw_avatar = True
            introduced.add(new)
        elif annotation.startswith("introduced(tautology,"):
            todos.append(([],node,False))
        elif annotation.startswith("inference("):
            args=fields(node.source[node.source.index("(")+1:-1])
            if len(args)!=3 or not args[2].startswith("[") or not args[2].endswith("]"):
                fail(f"{node.name}: malformed inference")
            parents=list(dict.fromkeys(name(p) for p in fields(args[2][1:-1]) if p))
            if not parents or any(p not in nodes for p in parents):
                fail(f"{node.name}: missing or forward parent {parents}")
            prev=[nodes[p] for p in parents]
            rule=args[0]
            if rule=="assume_negation":
                # c_$neg: the negation of the conjecture c, its only parent
                if len(prev)!=1 or prev[0].role!="conjecture" or node.role!="negated_conjecture":
                    fail(f"{node.name}: malformed negation of a conjecture")
                if tokens(node.formula) != tokens(f"~({prev[0].formula})"):
                    fail(f"{node.name}: not the negation of {prev[0].name}")
                negations.add(node.name)
            elif rule=="negpush_and_skolemize":
                if not (is_input(prev[0]) or prev[0].name in negations) or any(p.role!="definition" for p in prev[1:]):
                    fail(f"{node.name}: Skolemization is not attached to its input")
                old_symbols=set().union(*(symbols(p.formula) for p in prev))
                fresh=symbols(node.formula)-old_symbols
                if fresh:
                    if any(not t.startswith("$sk") or t in introduced or t in original_symbols for t in fresh):
                        fail(f"{node.name}: invalid Skolem symbol")
                    introduced |= fresh
                    skolem_steps += 1
                else:
                    todos.append((prev,node,prev[0].role=="conjecture"))
            else:
                if any(p.role=="conjecture" for p in prev):
                    fail(f"{node.name}: conjecture used without negation")
                todos.append((prev,node,False))
            saw_avatar |= rule in {"avatar_component","avatar_split"}
        else:
            fail(f"{node.name}: unsupported annotation")
        if any(s.startswith("gkc_avatar_") and s not in introduced for s in symbols(node.formula)-original_symbols):
            fail(f"{node.name}: undefined component")
        nodes[node.name] = node
        deps[node.name] = parents

    if not nodes or not todos:
        fail("empty or unchecked proof")
    final = next(reversed(nodes.values()))
    if final.kind != "cnf" or final.formula.strip("() \n\t") != "$false":
        fail("proof has no unconditional empty conclusion")
    reachable = set()
    pending = [final.name]
    while pending:
        node = pending.pop()
        if node not in reachable:
            reachable.add(node)
            pending.extend(deps[node])
    if not any(is_input(nodes[n]) for n in reachable):
        fail("empty conclusion has no input ancestor")
    for parents,node,negated in todos:
        result=check_e(parents,node,seconds,negate_first=negated)
        if result not in SATISFIED:
            fail(f"{node.name}: {'rejected' if result in CLOSED else 'unknown'} ({result})")
    return len(todos), skolem_steps, saw_avatar


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("proof",type=Path)
    parser.add_argument("input",type=Path)
    parser.add_argument("--seconds",type=int,default=10)
    parser.add_argument("--tptp",type=Path,default=Path(os.environ.get("TPTP",".")))
    args=parser.parse_args()
    try:
        checked, skolem, avatar=check(args.proof,args.input,args.tptp,args.seconds)
    except (ValueError,OSError) as exc:
        parser.exit(1,f"{args.proof}: {exc}\n")
    print(f"{checked} E entailments, {skolem} structurally checked Skolem introductions, AVATAR {int(avatar)}")


if __name__=="__main__":
    main()
