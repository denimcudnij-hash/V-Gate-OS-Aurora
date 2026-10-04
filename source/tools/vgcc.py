#!/usr/bin/env python3
"""Small C-to-VGS compiler for V-Gate OS Genesis."""

from __future__ import annotations

import ast
import re
import sys
from pathlib import Path

CALL = re.compile(r"^([A-Za-z_]\w*)\s*\((.*)\)\s*;$")
EDIT = re.compile(r"^vgs_edit_arg\s*\(\s*\)\s*;$")
IGNORED = re.compile(r"^(#.*|int\s+main\s*\([^)]*\)\s*\{|\}|return\s+0\s*;)$")


def split_arguments(text: str) -> list[str]:
    """Split a C call's comma-separated arguments without executing code."""
    result, start, depth, quote, escaped = [], 0, 0, None, False
    for index, character in enumerate(text):
        if quote:
            if escaped:
                escaped = False
            elif character == "\\":
                escaped = True
            elif character == quote:
                quote = None
        elif character in "\"'":
            quote = character
        elif character == "(":
            depth += 1
        elif character == ")":
            depth -= 1
        elif character == "," and depth == 0:
            result.append(text[start:index].strip())
            start = index + 1
    if quote or depth != 0:
        raise ValueError("unbalanced C call arguments")
    tail = text[start:].strip()
    return result + ([tail] if tail else [])


def string_literal(value: str) -> str:
    try:
        text = ast.literal_eval(value)
    except (SyntaxError, ValueError) as error:
        raise ValueError("expected a C string literal") from error
    if not isinstance(text, str) or "\r" in text or "\n" in text or "\0" in text:
        raise ValueError("VGC strings cannot contain line breaks or NUL")
    return text


def integer_expression(source: str) -> int:
    """Evaluate the side-effect-free integer expressions supported by maths.h."""
    try:
        node = ast.parse(source, mode="eval").body
    except SyntaxError as error:
        raise ValueError(f"invalid integer expression: {source}") from error

    def evaluate(item: ast.AST) -> int:
        if isinstance(item, ast.Constant) and isinstance(item.value, int):
            return item.value
        if isinstance(item, ast.Constant) and isinstance(item.value, str) and len(item.value) == 1:
            return ord(item.value)
        if isinstance(item, ast.UnaryOp) and isinstance(item.op, (ast.UAdd, ast.USub)):
            value = evaluate(item.operand)
            return value if isinstance(item.op, ast.UAdd) else -value
        if isinstance(item, ast.BinOp) and isinstance(item.op, (ast.Add, ast.Sub, ast.Mult, ast.Div, ast.FloorDiv, ast.Mod)):
            left, right = evaluate(item.left), evaluate(item.right)
            if isinstance(item.op, ast.Add): return left + right
            if isinstance(item.op, ast.Sub): return left - right
            if isinstance(item.op, ast.Mult): return left * right
            if isinstance(item.op, ast.Mod): return left % right
            return int(left / right)
        if isinstance(item, ast.Call) and isinstance(item.func, ast.Name):
            args = [evaluate(argument) for argument in item.args]
            if item.func.id == "abs" and len(args) == 1: return abs(args[0])
            if item.func.id == "min" and len(args) == 2: return min(args)
            if item.func.id == "max" and len(args) == 2: return max(args)
            if item.func.id == "pow" and len(args) == 2 and 0 <= args[1] <= 15: return args[0] ** args[1]
            if item.func.id == "clamp" and len(args) == 3: return max(args[1], min(args[0], args[2]))
        raise ValueError("only integer literals, + - * / %, and maths.h helpers are supported")

    return evaluate(node)


def format_printf(fmt: str, values: list[int]) -> str:
    output, index, argument = [], 0, 0
    while index < len(fmt):
        if fmt[index] != "%":
            output.append(fmt[index])
            index += 1
            continue
        if index + 1 >= len(fmt):
            raise ValueError("printf format ends with %")
        code = fmt[index + 1]
        index += 2
        if code == "%":
            output.append("%")
        elif code in "duc":
            if argument >= len(values):
                raise ValueError("printf needs another integer argument")
            value = values[argument]
            argument += 1
            output.append(chr(value) if code == "c" and 32 <= value < 127 else str(value if code != "u" else value & 0xFFFF))
        else:
            raise ValueError(f"printf supports only %d, %u, %c and %% (got %{code})")
    if argument != len(values):
        raise ValueError("printf has too many arguments")
    return "".join(output)


def compile_source(source: str) -> str:
    lines = ["VGS1"]
    for raw in source.splitlines():
        statement = raw.split("//", 1)[0].strip()
        if not statement or (statement.startswith("/*") and statement.endswith("*/")) or IGNORED.match(statement):
            continue
        if EDIT.match(statement):
            lines.append("sys edit $1")
            continue
        match = CALL.match(statement)
        if not match:
            raise ValueError(f"unsupported VGC statement: {raw.strip()}")
        function, arguments_text = match.groups()
        arguments = split_arguments(arguments_text)
        if function in ("vgs_echo", "vgs_command", "puts", "system") and len(arguments) == 1:
            value = string_literal(arguments[0])
            lines.append(("" if function in ("vgs_command", "system") else "echo ") + value)
        elif function == "putchar" and len(arguments) == 1:
            value = integer_expression(arguments[0])
            if not 32 <= value < 127:
                raise ValueError("putchar accepts printable ASCII only")
            lines.append("echo " + chr(value))
        elif function == "printf" and arguments:
            value = format_printf(string_literal(arguments[0]), [integer_expression(item) for item in arguments[1:]])
            lines.append("echo " + value)
        else:
            raise ValueError(f"unsupported VGC call: {function}")
    return "\r\n".join(lines) + "\r\n"


def main() -> int:
    if len(sys.argv) != 3:
        print("Usage: vgcc.py INPUT.C OUTPUT.VGS", file=sys.stderr)
        return 2
    source, output = map(Path, sys.argv[1:])
    try:
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(compile_source(source.read_text(encoding="utf-8")), encoding="ascii")
    except (OSError, UnicodeError, SyntaxError, ValueError) as error:
        print(f"VGC: {error}", file=sys.stderr)
        return 1
    print(f"VGC: {source.name} -> {output.name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
