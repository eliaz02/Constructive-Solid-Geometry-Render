#!/usr/bin/env python3
"""
openscad_to_json.py
-------------------
Converts an OpenSCAD .csg file (exported with File > Export > Export as CSG...)
into the JSON format expected by the CSG SDF Renderer.

Usage:
    python openscad_to_json.py input.csg output.json

Supported primitives:  sphere, cylinder, cube
Supported operations:  union, difference, intersection
Supported modifiers:   multmatrix, color
"""

import re
import json
import sys
import math
import copy


# ---------------------------------------------------------------------------
# 1. Tokeniser
# ---------------------------------------------------------------------------

TOKEN_RE = re.compile(
    r'(?P<word>[a-zA-Z_$][a-zA-Z0-9_$]*)'   # identifiers / keywords
    r'|(?P<num>-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?)'  # numbers
    r'|(?P<punct>[\[\](){},=])'              # punctuation
    r'|(?P<semi>;)'                          # semicolons (ignored)
    r'|(?P<skip>\s+|//[^\n]*|/\*.*?\*/)',    # whitespace / comments
    re.DOTALL
)


def tokenise(src: str):
    tokens = []
    for m in TOKEN_RE.finditer(src):
        kind = m.lastgroup
        if kind == 'skip' or kind == 'semi':
            continue
        tokens.append((kind, m.group()))
    return tokens


# ---------------------------------------------------------------------------
# 2. Parser – produces a simple AST
# ---------------------------------------------------------------------------

class Parser:
    def __init__(self, tokens):
        self.tok = tokens
        self.pos = 0

    def peek(self):
        if self.pos < len(self.tok):
            return self.tok[self.pos]
        return (None, None)

    def consume(self, expected_kind=None, expected_val=None):
        kind, val = self.tok[self.pos]
        if expected_kind and kind != expected_kind:
            raise SyntaxError(f"Expected kind {expected_kind}, got {kind!r} ({val!r}) at tok {self.pos}")
        if expected_val and val != expected_val:
            raise SyntaxError(f"Expected {expected_val!r}, got {val!r} at tok {self.pos}")
        self.pos += 1
        return val

    def parse_number(self):
        kind, val = self.peek()
        if kind == 'num':
            self.pos += 1
            return float(val)
        if kind == 'word' and val in ('true', 'false'):
            self.pos += 1
            return val == 'true'
        raise SyntaxError(f"Expected number at tok {self.pos}: {self.peek()}")

    def parse_array(self):
        self.consume('punct', '[')
        items = []
        while True:
            k, v = self.peek()
            if k == 'punct' and v == ']':
                self.pos += 1
                break
            if k == 'punct' and v == '[':
                items.append(self.parse_array())
            else:
                items.append(self.parse_number())
            k, v = self.peek()
            if k == 'punct' and v == ',':
                self.pos += 1
        return items

    def parse_params(self):
        """Parse (key=val, key=val, ...) or () or ([arr], ...) into a dict.
        Positional args (no key=) are stored in params['_positional'] list."""
        self.consume('punct', '(')
        params = {}
        positional = []
        while True:
            k, v = self.peek()  
            if k == 'punct' and v == ')':
                self.pos += 1
                break
            # Check if it's a named parameter (word followed by '=')
            if k == 'word':
                # Look ahead to see if next token is '='
                if self.pos + 1 < len(self.tok) and self.tok[self.pos + 1] == ('punct', '='):
                    name = self.consume('word')
                    self.consume('punct', '=')
                    k2, v2 = self.peek()
                    if k2 == 'punct' and v2 == '[':
                        params[name] = self.parse_array()
                    elif k2 == 'num':
                        params[name] = self.parse_number()
                    elif k2 == 'word':
                        self.pos += 1
                        if v2 in ('true', 'false'):
                            params[name] = (v2 == 'true')
                        else:
                            params[name] = v2
                    else:
                        params[name] = None
                        self.pos += 1
                else:
                    # Positional word argument
                    word_val = self.consume('word')
                    positional.append(word_val)
            elif k == 'punct' and v == '[':
                # Positional array argument
                positional.append(self.parse_array())
            elif k == 'num':
                positional.append(self.parse_number())
            else:
                self.pos += 1  # skip unknown
            k3, v3 = self.peek()
            if k3 == 'punct' and v3 == ',':
                self.pos += 1
        if positional:
            params['_positional'] = positional
        return params

    def parse_children(self):
        """Parse { child* }"""
        self.consume('punct', '{')
        children = []
        while True:
            k, v = self.peek()
            if k == 'punct' and v == '}':
                self.pos += 1
                break
            children.append(self.parse_node())
        return children

    def parse_node(self):
        """Parse one CSG node."""
        k, name = self.peek()
        if k != 'word':
            raise SyntaxError(f"Expected node name at {self.pos}: {self.peek()}")
        self.pos += 1

        node = {'type': name, 'params': {}, 'children': []}

        k2, v2 = self.peek()
        if k2 == 'punct' and v2 == '(':
            node['params'] = self.parse_params()

        k3, v3 = self.peek()
        if k3 == 'punct' and v3 == '{':
            node['children'] = self.parse_children()
        else:
            # semicolon / empty already consumed by tokeniser
            pass

        return node


def parse_csg(src: str):
    tokens = tokenise(src)
    p = Parser(tokens)
    roots = []
    while p.pos < len(p.tok):
        roots.append(p.parse_node())
    # Usually there's one top-level node; wrap in union if many.
    if len(roots) == 1:
        return roots[0]
    return {'type': 'union', 'params': {}, 'children': roots}


# ---------------------------------------------------------------------------
# 3. AST → Flat JSON conversion
# ---------------------------------------------------------------------------

IDENTITY = [[1,0,0,0],[0,1,0,0],[0,0,0,1],[0,0,0,1]]

PRIMITIVE_TYPES = {
    'sphere': 0,
    'cube':   1,
    'cylinder': 2,
}

OP_IDS = {
    'union':        -1,
    'difference':   -3,
    'intersection': -2,
}


def mat4_mul(A, B):
    """Multiply two 4x4 row-major matrices."""
    C = [[0]*4 for _ in range(4)]
    for i in range(4):
        for j in range(4):
            C[i][j] = sum(A[i][k] * B[k][j] for k in range(4))
    return C


class Converter:
    def __init__(self):
        self.primitives = []
        self.nodes_ids = []    # node id (-1 = union, -2 = inter, -3 = diff, 0..n = prim)
        self.parents = []
        self.children_lists = []   # list of lists of child indices

    def _add_node(self, node_id, parent_idx):
        idx = len(self.nodes_ids)
        self.nodes_ids.append(node_id)
        self.parents.append(parent_idx if parent_idx is not None else -1)
        self.children_lists.append([])
        if parent_idx is not None:
            self.children_lists[parent_idx].append(idx)
        return idx

    def _identity(self):
        return [[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]]

    def walk(self, ast_node, parent_idx, current_mat, current_color):
        ntype = ast_node['type']
        params = ast_node['params']
        children = ast_node['children']

        # --- modifiers that don't create a scene-graph node ---

        if ntype == 'multmatrix':
            # CSG format: multmatrix([[...]])  — matrix is a positional arg
            m = params.get('m')
            if m is None:
                pos_args = params.get('_positional', [])
                if pos_args:
                    m = pos_args[0]
            if m is None:
                m = [[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]]
            if m and not isinstance(m[0], list):
                m = [m[i*4:(i+1)*4] for i in range(4)]
            new_mat = mat4_mul(current_mat, m)
            for ch in children:
                self.walk(ch, parent_idx, new_mat, current_color)
            return

        if ntype == 'color':
            c = params.get('c')
            if c is None:
                pos_args = params.get('_positional', [])
                if pos_args:
                    c = pos_args[0]
            if c is None or not isinstance(c, list):
                c = [1,1,1,1]
            rgba = (list(c) + [1.0])[:4]
            for ch in children:
                self.walk(ch, parent_idx, current_mat, rgba)
            return

        # --- CSG operations ---
        if ntype in OP_IDS:
            node_op_id = OP_IDS[ntype]
            idx = self._add_node(node_op_id, parent_idx)
            for ch in children:
                self.walk(ch, idx, current_mat, current_color)
            return

        # --- primitives ---
        if ntype in PRIMITIVE_TYPES:
            prim_type = PRIMITIVE_TYPES[ntype]

            # Build the matrix with geometry-specific scale
            mat = [row[:] for row in current_mat]  # copy

            if ntype == 'sphere':
                r = float(params.get('r', params.get('r1', 1.0)))
                scale = [[r,0,0,0],[0,r,0,0],[0,0,r,0],[0,0,0,1]]
                mat = mat4_mul(current_mat, scale)

            elif ntype == 'cylinder':
                r = float(params.get('r1', params.get('r', 1.0)))
                h = float(params.get('h', 1.0))
                scale = [[r,0,0,0],[0,r,0,0],[0,0,h,0],[0,0,0,1]]
                mat = mat4_mul(current_mat, scale)

            elif ntype == 'cube':
                size = params.get('size', [1,1,1])
                if isinstance(size, (int, float)):
                    size = [float(size)]*3
                sx, sy, sz = float(size[0]), float(size[1]), float(size[2])
                scale = [[sx,0,0,0],[0,sy,0,0],[0,0,sz,0],[0,0,0,1]]
                mat = mat4_mul(current_mat, scale)

            # Row-major 4x4 for JSON
            prim = {
                'matrix': mat,
                'color': list(current_color),
                'type': prim_type,
                'id_node': None,  # filled in below
            }
            prim_idx_in_prims = len(self.primitives)
            # positive node id = index in primitives list (0-based)
            idx = self._add_node(prim_idx_in_prims, parent_idx)
            prim['id_node'] = idx
            self.primitives.append(prim)
            return

        # Unknown modifier/node – recurse into children transparently
        for ch in children:
            self.walk(ch, parent_idx, current_mat, current_color)


def convert(ast):
    c = Converter()
    identity = [[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]]
    default_color = [1.0, 1.0, 1.0, 1.0]

    # Create a synthetic root if top level is already an operation
    c.walk(ast, None, identity, default_color)

    # Build children lists: None for leaf nodes
    children_out = []
    for ch_list in c.children_lists:
        children_out.append(ch_list if ch_list else None)

    return {
        'primitives': c.primitives,
        'nodes': c.nodes_ids,
        'parent': c.parents,
        'children': children_out,
    }


# ---------------------------------------------------------------------------
# 4. Main
# ---------------------------------------------------------------------------

def main():
    if len(sys.argv) < 2:
        print("Usage: python openscad_to_json.py input.csg [output.json]")
        sys.exit(1)

    input_path = sys.argv[1]
    output_path = sys.argv[2] if len(sys.argv) >= 3 else input_path.replace('.csg', '.json')

    with open(input_path, 'r') as f:
        src = f.read()

    ast = parse_csg(src)
    result = convert(ast)

    with open(output_path, 'w') as f:
        json.dump(result, f, indent=2)

    print(f"Converted {input_path} -> {output_path}")
    print(f"  {len(result['primitives'])} primitive(s),  {len(result['nodes'])} node(s)")


if __name__ == '__main__':
    main()
