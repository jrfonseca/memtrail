#!/usr/bin/env python3
'''Unit tests for the memtrail script, run by `make test`.'''


import importlib.machinery
import importlib.util
import io
import os
import unittest


def load_memtrail():
    # The script has no .py extension, so it can't simply be imported.
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'memtrail')
    loader = importlib.machinery.SourceFileLoader('memtrail', path)
    spec = importlib.util.spec_from_loader('memtrail', loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


memtrail = load_memtrail()


def make_tree(costs):
    root = memtrail.TreeNode()
    for label, cost in costs:
        child = memtrail.TreeNode(label)
        child.cost = cost
        child.count = 1
        root.children[label] = child
        root.cost += cost
        root.count += 1
    return root


class TreeNodeTest(unittest.TestCase):

    def test_pruned_children_are_summed(self):
        root = make_tree([('big', 970), ('a', 10), ('b', 10), ('c', 10)])
        stream = io.StringIO()
        root.write(stream, threshold=0.05)
        self.assertEqual(
            stream.getvalue().splitlines()[-1],
            '-> 3.00% (30B, 3x) in 3 places, all below the 5.00% threshold')


class FilterTest(unittest.TestCase):

    def setUp(self):
        self.symbolTable = memtrail.SymbolTable()
        frames = []
        for addr, moduleNo, modulePath in [
            (0x3000, 0, None),  # unknown module
            (0x1000, 1, '/usr/lib/libfoo.so'),
            (0x2000, 2, '/usr/bin/app'),
        ]:
            key = addr, moduleNo
            self.symbolTable.addSymbol(key, addr, modulePath, addr & 0xff)
            frames.append(key)
        self.alloc = memtrail.Allocation(0x10000, 16, tuple(frames))

    def accepts(self, **kwargs):
        return memtrail.Filter(**kwargs)(self.alloc, self.symbolTable)

    def test_include_module(self):
        self.assertTrue(self.accepts(include_modules=['libfoo']))
        self.assertFalse(self.accepts(include_modules=['libbar']))

    def test_exclude_module(self):
        self.assertFalse(self.accepts(exclude_modules=['libfoo']))
        self.assertTrue(self.accepts(exclude_modules=['libbar']))


if __name__ == '__main__':
    unittest.main()


# vim:set sw=4 ts=4 et:
