#!/usr/bin/env python3
"""obj2wire keeps outlines, never diagonals, and says so when it cannot.

A mono game draws edges, so the one thing that must not happen is a quad
coming out with a diagonal across it: the model would still draw, still look
roughly right, and be wrong. Shared edges must come out once, and `l` lines
must come through, since a runway's centre stripe has no face behind it.

Usage:
    test_obj2wire.py
"""

import os
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
REPO_ROOT = os.path.dirname(TOOLS)
sys.path.insert(0, TOOLS)

import obj2wire  # noqa: E402

failures = []


def check(ok, what):
    if not ok:
        failures.append(what)
        print("FAIL %s" % what)


def write(directory, name, text):
    path = os.path.join(directory, name)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)
    return path


def test_outlines_not_triangles():
    with tempfile.TemporaryDirectory() as work:
        # Two quads sharing an edge, and a line on its own.
        path = write(work, "m.obj", "\n".join([
            "v 0 0 0", "v 1 0 0", "v 1 1 0", "v 0 1 0", "v 2 0 0", "v 2 1 0",
            "v 5 5 5", "v 6 6 6",
            "f 1 2 3 4", "f 2 5 6 3", "l 7 8", ""]))
        vertices, edges = obj2wire.parse(path)
        check(len(vertices) == 8, "every vertex is kept")
        check(len(edges) == 8, "two quads sharing an edge are seven edges, "
                               "and the line is one more (got %d)" % len(edges))
        check((0, 2) not in edges and (1, 3) not in edges,
              "no quad grows a diagonal")
        check((6, 7) in edges, "an `l` element comes through as an edge")


def test_output_compiles_to_the_struct():
    with tempfile.TemporaryDirectory() as work:
        path = write(work, "gate.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")
        cpp = os.path.join(work, "out", "gate.cpp")
        hpp = os.path.join(work, "out", "gate.hpp")
        code = obj2wire.main([path, "--out-cpp", cpp, "--out-hpp", hpp,
                              "--name", "gate", "--namespace", "my-game"])
        check(code == 0, "a triangle converts")
        with open(cpp, encoding="utf-8") as handle:
            body = handle.read()
        with open(hpp, encoding="utf-8") as handle:
            header = handle.read()
        check("namespace my_game" in header,
              "a dash in the slug becomes an underscore in the namespace")
        check("const pse::WireMesh gate = {k_vertices, 3, k_edges, 3, 16};" in body,
              "the table names its counts and scale")
        check(re.search(r"k_vertices\[\] = \{\s*0, 0, 0, 16, 0, 0, 0, 16, 0,", body),
              "coordinates are scaled to model units")


def test_errors_are_errors():
    with tempfile.TemporaryDirectory() as work:
        empty = write(work, "empty.obj", "v 0 0 0\n")
        check(obj2wire.main([empty, "--out-cpp", os.path.join(work, "a.cpp"),
                             "--out-hpp", os.path.join(work, "a.hpp"),
                             "--name", "a", "--namespace", "a"]) != 0,
              "a model with no edges is refused, not drawn as nothing")
        huge = write(work, "huge.obj", "v 0 0 0\nv 9000 0 0\nl 1 2\n")
        check(obj2wire.main([huge, "--out-cpp", os.path.join(work, "b.cpp"),
                             "--out-hpp", os.path.join(work, "b.hpp"),
                             "--name", "b", "--namespace", "b"]) != 0,
              "a coordinate that overflows int16 is refused, not wrapped")


def test_every_committed_wire_model_converts():
    found = 0
    for root, _dirs, files in os.walk(os.path.join(REPO_ROOT, "games")):
        if "models.cmake" not in files:
            continue
        with open(os.path.join(root, "models.cmake"), encoding="utf-8") as h:
            text = h.read()
        block = re.search(r"_wire_files\s*(.*?)\)", text, re.S)
        if not block:
            continue
        for name in block.group(1).split():
            found += 1
            path = os.path.join(root, "models", name)
            check(os.path.isfile(path), "%s exists" % path)
            if os.path.isfile(path):
                try:
                    vertices, _ = obj2wire.parse(path)
                    check(len(vertices) <= 64,
                          "%s fits the renderer's 64 vertex budget" % path)
                except obj2wire.ObjParseError as error:
                    check(False, str(error))
    check(found > 0, "there are wire models to check")


def main():
    test_outlines_not_triangles()
    test_output_compiles_to_the_struct()
    test_errors_are_errors()
    test_every_committed_wire_model_converts()
    if failures:
        print("obj2wire: %d check(s) failed" % len(failures))
        return 1
    print("obj2wire: all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
