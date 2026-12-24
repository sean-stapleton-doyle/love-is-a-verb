#!/usr/bin/env python3
"""Check that the agent docs name things that exist.

Reads AGENTS.md and docs/agents/*.md and fails if any of them names:

- a repo path (such as Source/PluginEditor.cpp or scripts/rename.py) that
  doesn't exist,
- a pnpm script (`pnpm test`) that ui/package.json doesn't define, or
- a C++ name with a namespace (`webview::findResource`) whose last part
  appears nowhere in Source/ or tests/.

Generated paths (ui/dist, build/, .cpm/, node_modules) and paths with a
placeholder in them (<target>, *) are skipped.
"""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

DOCS = [ROOT / "AGENTS.md", *sorted((ROOT / "docs" / "agents").glob("*.md"))]

ROOT_FILES = {"CMakeLists.txt", "AGENTS.md", "CLAUDE.md", "README.md", "LICENSE", "NOTICES.md"}
PATH_PATTERN = re.compile(r"(?<![\w./~-])((?:Source|ui|tests|scripts|docs|cmake|\.github)/[\w./<>*-]*)")
BACKTICKED = re.compile(r"`([^`\n]+)`")
PNPM_PATTERN = re.compile(r"\bpnpm (?:--dir \S+ )?([a-z][\w:-]*)")
QUALIFIED = re.compile(r"^(?:[A-Za-z_]\w*::)+([A-Za-z_]\w*)")

GENERATED = ("ui/dist", "ui/node_modules", "build", ".cpm")
PNPM_COMMANDS = {"install", "add", "remove", "update", "exec", "dlx", "run", "peers"}


def is_skipped(path: str) -> bool:
    return any(c in path for c in "<>*") or path.startswith(GENERATED)


def source_text() -> str:
    files = [*ROOT.glob("Source/**/*.[ch]*"), *ROOT.glob("tests/*.[ch]*")]
    return "\n".join(f.read_text(errors="replace") for f in files)


def main() -> int:
    scripts = set(json.loads((ROOT / "ui" / "package.json").read_text())["scripts"])
    code = source_text()
    problems: list[str] = []

    for doc in DOCS:
        name = doc.relative_to(ROOT)
        text = doc.read_text()

        for number, line in enumerate(text.splitlines(), start=1):
            where = f"{name}:{number}"

            for match in PATH_PATTERN.finditer(line):
                path = match.group(1).rstrip(".,:;)")
                if not is_skipped(path) and not (ROOT / path).exists():
                    problems.append(f"{where}: no such path: {path}")

            for match in BACKTICKED.finditer(line):
                token = match.group(1).strip()

                if token in ROOT_FILES and not (ROOT / token).exists():
                    problems.append(f"{where}: no such file: {token}")

                qualified = QUALIFIED.match(token)
                if qualified and not token.startswith("juce::") and not re.search(rf"\b{re.escape(qualified.group(1))}\b", code):
                    problems.append(f"{where}: {token} appears nowhere in Source/ or tests/")

            for match in PNPM_PATTERN.finditer(line):
                script = match.group(1)
                if script not in scripts and script not in PNPM_COMMANDS:
                    problems.append(f"{where}: ui/package.json has no script '{script}'")

    for problem in problems:
        print(problem)

    if problems:
        print(f"check-docs: {len(problems)} problem(s) in the agent docs", file=sys.stderr)
        return 1

    print(f"check-docs: {len(DOCS)} files, everything they name exists")
    return 0


if __name__ == "__main__":
    sys.exit(main())
