#!/usr/bin/env python3
"""A Thumby game is wired up the way the build and the gallery assume.

`thumby: true` in game.yml is what CI reads to build a Thumby .uf2, and
add_thumby_game() in the game's CMakeLists.txt is what actually makes one.
They are two statements of the same fact, so they have to agree: a flag with
no call fails the build job with nothing produced, and a call with no flag is
a Thumby build nobody ever runs.

The Thumby has no 32blit SDK, so nothing the Thumby build compiles may
include it, and the game has to export the pse::MonoGame the generated
main() calls, named after its slug.

Reading the source rather than compiling it is the same bargain
test_game_entry.py makes: there is no SDK on a machine running these tests.

Usage:
    test_thumby_games.py
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
REPO_ROOT = os.path.dirname(TOOLS)
sys.path.insert(0, TOOLS)

from build_plan import discover_games  # noqa: E402

failures = []


def check(ok, what):
    if not ok:
        failures.append(what)
        print("FAIL %s" % what)


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    return text


def strip_cmake_comments(text):
    return re.sub(r"#[^\n]*", "", text)


THUMBY_CALL = re.compile(r"add_thumby_game\s*\(\s*([\w-]+)(.*?)\)", re.S)
MONO_EXPORT = re.compile(r"^\s*PSE_MONO_GAME\s*\(\s*([A-Za-z0-9_]+)", re.M)


def thumby_sources(game):
    path = os.path.join(game.directory, "CMakeLists.txt")
    if not os.path.isfile(path):
        return None
    with open(path, encoding="utf-8") as handle:
        match = THUMBY_CALL.search(strip_cmake_comments(handle.read()))
    if not match:
        return None
    sources = re.search(r"SOURCES\s+(.*?)(?:\b(?:WIRES|DEFINES)\b|$)",
                        match.group(2), re.S)
    return (match.group(1), sources.group(1).split() if sources else [])


def test_flag_and_call_agree():
    for game in discover_games():
        call = thumby_sources(game)
        if game.thumby:
            check(call is not None,
                  "%s says thumby: true but its CMakeLists.txt never calls "
                  "add_thumby_game, so CI would build nothing" % game.slug)
        else:
            check(call is None,
                  "%s calls add_thumby_game without thumby: true in game.yml, "
                  "so CI would never build it" % game.slug)


def test_thumby_sources_are_sdk_free_and_export_the_game():
    for game in discover_games():
        call = thumby_sources(game)
        if call is None:
            continue
        name, sources = call
        check(name == game.slug, "%s: add_thumby_game names %r, not its slug"
              % (game.slug, name))
        check(bool(sources), "%s: add_thumby_game lists SOURCES" % game.slug)
        exports = []
        for source in sources:
            path = os.path.join(game.directory, source)
            check(os.path.isfile(path), "%s: %s exists" % (game.slug, source))
            if not os.path.isfile(path):
                continue
            with open(path, encoding="utf-8") as handle:
                text = strip_comments(handle.read())
            check("32blit.hpp" not in text,
                  "%s: %s includes the 32blit SDK, which the Thumby does not "
                  "have" % (game.slug, source))
            exports += MONO_EXPORT.findall(text)
        want = game.slug.replace("-", "_")
        check(exports == [want],
              "%s: the Thumby sources export exactly one PSE_MONO_GAME(%s), "
              "found %r" % (game.slug, want, exports))


def test_this_test_can_see_the_thing_it_looks_for():
    check(any(g.thumby for g in discover_games()),
          "at least one game is built for the Thumby")
    check(bool(MONO_EXPORT.search("PSE_MONO_GAME(skylark, a, b, c);")),
          "the export pattern matches")
    check(not MONO_EXPORT.search("// PSE_MONO_GAME(x, a, b, c);".replace(
        "// ", "x ")), "and only at the start of a line")


def main():
    test_this_test_can_see_the_thing_it_looks_for()
    test_flag_and_call_agree()
    test_thumby_sources_are_sdk_free_and_export_the_game()
    if failures:
        print("thumby_games: %d check(s) failed" % len(failures))
        return 1
    print("thumby_games: all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
