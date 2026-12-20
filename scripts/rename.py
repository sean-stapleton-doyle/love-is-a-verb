#!/usr/bin/env python3
"""Turn this template into your own plugin.

Rewrites the identity block at the top of CMakeLists.txt (including the
plugin kind: effect, instrument or midi-effect), the page's title
and heading (ui/index.html) and the page package's name (ui/package.json).
The C++ classes (PluginProcessor, PluginEditor) and the webview namespace
are generic, so they stay as they are.

    scripts/rename.py "Tape Wobble" --company "Acme Audio" \\
        --bundle-id com.acmeaudio.tapewobble --manufacturer Acme --code Tpw1 \\
        --kind effect

Run it on a clean git tree, so `git diff` shows what changed.
"""

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def fail(message: str) -> None:
    print(f"rename.py: {message}", file=sys.stderr)
    sys.exit(1)


def target_from(product: str) -> str:
    words = re.findall(r"[A-Za-z0-9]+", product)
    target = "".join(w[:1].upper() + w[1:] for w in words)
    if not target or not target[0].isalpha():
        fail(f'can\'t make a CMake target from "{product}": pass --target')
    return target


def check_arguments(args: argparse.Namespace) -> None:
    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_]*", args.target):
        fail(f'--target "{args.target}" must be letters, digits and underscores, starting with a letter')

    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9-]*(\.[A-Za-z0-9-]+)+", args.bundle_id):
        fail(f'--bundle-id "{args.bundle_id}" must be reverse-DNS, such as com.yourcompany.yourplugin')

    # JUCE's rules for the two codes (see PLUGIN_MANUFACTURER_CODE and
    # PLUGIN_CODE in JUCE's CMake API docs). GarageBand wants the
    # manufacturer code's first letter upper-case and the rest lower-case.
    if not re.fullmatch(r"[A-Z][a-z0-9]{3}", args.manufacturer):
        fail(f'--manufacturer "{args.manufacturer}" must be 4 characters: an upper-case letter, then lower-case letters or digits')

    if not re.fullmatch(r"[A-Za-z0-9]{4}", args.code) or sum(c.isupper() for c in args.code) != 1:
        fail(f'--code "{args.code}" must be 4 letters or digits with exactly one upper-case letter')

    for name, value in (("product name", args.product), ("--company", args.company)):
        if '"' in value or "\\" in value or "$" in value:
            fail(f"the {name} can't contain quotes, backslashes or $")


def git_is_clean() -> bool:
    result = subprocess.run(
        ["git", "status", "--porcelain"], cwd=ROOT, capture_output=True, text=True, check=False
    )
    return result.returncode == 0 and result.stdout.strip() == ""


def set_cmake(text: str, variable: str, value: str) -> str:
    pattern = re.compile(rf'^(set\({variable}\s+)"[^"]*"\)', re.MULTILINE)
    text, count = pattern.subn(lambda m: f'{m.group(1)}"{value}")', text)
    if count != 1:
        fail(f"CMakeLists.txt has no single set({variable} ...) line")
    return text


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("product", help='the name people see, such as "Tape Wobble"')
    parser.add_argument("--company", required=True, help="your company or your own name")
    parser.add_argument("--bundle-id", required=True, help="reverse-DNS, such as com.acmeaudio.tapewobble")
    parser.add_argument("--manufacturer", required=True, help="your 4-character manufacturer code, such as Acme")
    parser.add_argument("--code", required=True, help="the plugin's 4-character code, such as Tpw1")
    parser.add_argument(
        "--kind",
        choices=["effect", "instrument", "midi-effect"],
        default="effect",
        help="effect: audio in and out; instrument: MIDI in, audio out; midi-effect: MIDI in and out (default: effect)",
    )
    parser.add_argument("--target", help="the CMake target (default: the product name without spaces)")
    parser.add_argument("--force", action="store_true", help="run even if the git tree has changes")
    args = parser.parse_args()

    args.target = args.target or target_from(args.product)
    check_arguments(args)

    if not args.force and not git_is_clean():
        fail("the git tree has changes (or this isn't a git repo): commit them first, or pass --force")

    cmake = ROOT / "CMakeLists.txt"
    text = cmake.read_text()
    for variable, value in (
        ("PLUGIN_TARGET", args.target),
        ("PLUGIN_PRODUCT_NAME", args.product),
        ("PLUGIN_COMPANY", args.company),
        ("PLUGIN_BUNDLE_ID", args.bundle_id),
        ("PLUGIN_MANUFACTURER_CODE", args.manufacturer),
        ("PLUGIN_CODE", args.code),
        ("PLUGIN_KIND", args.kind),
    ):
        text = set_cmake(text, variable, value)
    cmake.write_text(text)

    page = ROOT / "ui" / "index.html"
    html = page.read_text()
    escaped = args.product.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    html, titles = re.subn(r"<title>[^<]*</title>", f"<title>{escaped}</title>", html)
    html, headings = re.subn(r"<h1>[^<]*</h1>", f"<h1>{escaped}</h1>", html)
    if titles != 1 or headings != 1:
        fail("ui/index.html needs exactly one <title> and one <h1>")
    page.write_text(html)

    package_file = ROOT / "ui" / "package.json"
    package = json.loads(package_file.read_text())
    package["name"] = re.sub(r"[^a-z0-9]+", "-", args.product.lower()).strip("-") + "-ui"
    package_file.write_text(json.dumps(package, indent=2) + "\n")

    print(f'Renamed to "{args.product}", a {args.kind} (target {args.target}, {args.bundle_id}, {args.manufacturer}/{args.code}).')
    print("Next: delete build/ and configure again, since the target name changed.")
    print("The README still describes the template: rewrite it for your plugin.")


if __name__ == "__main__":
    main()
