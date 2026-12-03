#!/usr/bin/env python3
'''Unit tests for the memtrail script, run by `make test`.'''


import contextlib
import gzip
import importlib.machinery
import importlib.util
import io
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest


MEMTRAIL = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'memtrail')


def load_memtrail():
    # The script has no .py extension, so it can't simply be imported.
    loader = importlib.machinery.SourceFileLoader('memtrail', MEMTRAIL)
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


class AllocationTest(unittest.TestCase):

    def test_str(self):
        self.assertEqual(str(memtrail.Allocation(0x1000, 16, ())), '0x1000+16')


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


class ParserTest(unittest.TestCase):

    # An uncompressed trace with two snapshot markers
    TRACE = struct.pack('B', struct.calcsize('P')) + struct.pack('Pl', 0, 0) * 2

    def parse(self, data):
        with tempfile.TemporaryDirectory() as tmpdir:
            path = os.path.join(tmpdir, 'memtrail.data')
            with open(path, 'wb') as stream:
                stream.write(data)
            stderr = io.StringIO()
            with contextlib.redirect_stderr(stderr), \
                 contextlib.redirect_stdout(io.StringIO()):
                memtrail.Dumper(path).parse()
        return stderr.getvalue()

    def test_complete(self):
        self.assertEqual(self.parse(self.TRACE), '')

    def test_truncated(self):
        self.assertIn('truncated', self.parse(self.TRACE[:-5]))

    def test_pointer_size(self):
        # e.g. a trace recorded from a 32-bit program, read on a 64-bit host
        data = struct.pack('B', struct.calcsize('P') // 2) + self.TRACE[1:]
        with self.assertRaises(SystemExit) as cm:
            self.parse(data)
        self.assertIn('pointer size', str(cm.exception.code))

    def test_progress(self):
        # gzip records the uncompressed size of the last member only (and
        # modulo 4 GiB), so it can't be used to measure progress.
        header, events = self.TRACE[:1], self.TRACE[1:] * 1000
        data = gzip.compress(header + events) + gzip.compress(events[:16])
        with tempfile.TemporaryDirectory() as tmpdir:
            path = os.path.join(tmpdir, 'memtrail.data')
            with open(path, 'wb') as stream:
                stream.write(data)
            parser = memtrail.Parser(path)
            progress = []
            parser.handle_event = lambda *args: progress.append(parser.progress())
            parser.parse()
        self.assertTrue(all(0 <= p <= 100 for p in progress), (min(progress), max(progress)))


class RecordTest(unittest.TestCase):

    def test_missing_library(self):
        # A copy of the script without libmemtrail.so next to it
        with tempfile.TemporaryDirectory() as tmpdir:
            script = os.path.join(tmpdir, 'memtrail')
            shutil.copy(MEMTRAIL, script)
            p = subprocess.run([sys.executable, script, 'record', 'true'],
                               capture_output=True, text=True)
        self.assertEqual(p.returncode, 1)
        self.assertIn('libmemtrail.so not found', p.stderr)


if __name__ == '__main__':
    unittest.main()


# vim:set sw=4 ts=4 et:
