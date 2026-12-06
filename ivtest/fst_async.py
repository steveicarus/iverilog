"""Compare complete serial/background traces and exercise adapter fault paths."""
import argparse
import hashlib
import gzip
import io
from pathlib import Path
import struct
import subprocess
import tempfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--reader', type=Path, required=True)
p.add_argument('--writer', type=Path, required=True)
p.add_argument('--suffix', default='')
a = p.parse_args()
reader, writer = a.reader.resolve(), a.writer.resolve()
source = Path(__file__).resolve().parent / 'ivltests/fst_async.v'


def digest(path):
    value = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024*1024), b''):
            value.update(chunk)
    return value.hexdigest()


with tempfile.TemporaryDirectory(prefix='fst-async-') as tmp:
    work = Path(tmp)

    def run(args):
        return subprocess.check_output([str(x) for x in args], cwd=work,
                                       stderr=subprocess.STDOUT, timeout=120)

    def decode(wave, check_alias=False):
        # Readers can repair a wrong count; verify raw section boundaries first.
        data = wave.read_bytes()
        if data and data[0] == 254:  # FST gzip wrapper used by -fst-space.
            assert len(data) >= 17
            length, uncompressed = struct.unpack('>QQ', data[1:17])
            assert length == len(data)-1
            data = gzip.decompress(data[17:])
            assert len(data) == uncompressed
        size = len(data)
        with io.BytesIO(data) as stream:
            header = stream.read(73)
            assert len(header) == 73 and header[0] == 0
            declared = struct.unpack('>Q', header[65:73])[0]
            actual = 0
            stream.seek(0)
            while tag := stream.read(1):
                length_bytes = stream.read(8)
                assert len(length_bytes) == 8
                length = struct.unpack('>Q', length_bytes)[0]
                assert length >= 8 and stream.tell()+length-8 <= size
                actual += tag[0] in (1, 5, 8)
                stream.seek(length-8, 1)
            assert actual == declared, (declared, actual)
        decoded = work/'decoded.txt'
        with decoded.open('wb') as output:
            subprocess.run([str(reader), str(wave)], stdout=output,
                           stderr=subprocess.PIPE, check=True, timeout=120)
        if check_alias:
            variables = {}
            with decoded.open('rb') as stream:
                for line in stream:
                    if line.startswith(b'VALUE '): break
                    if line.startswith(b'VAR '):
                        fields = line.split()
                        variables[fields[3]] = fields[1]
            assert variables[b'bench.clk'] == variables[b'bench.aliases.clk']
        result = digest(decoded)
        decoded.unlink()
        return result

    run(['iverilog'+a.suffix, '-g2012', '-s', 'bench', '-o', 'sim.vvp', source])
    for scenario in ('normal', 'off', 'limit', 'late-limit', 'zero', 'late', 'zero-limit', 'negative-limit'):
        for packing in ([], ['-fst-speed'], ['-fst-space']):
            reference = None
            for mode in ('-fst', '-fst-parallel'):
                output = run(['vvp'+a.suffix, 'sim.vvp', mode, *packing, '+'+scenario])
                assert b'serial writer' not in output, output
                result = decode(work/'async.fst', check_alias=True)
                if reference is None: reference = result
                assert result == reference, (scenario, packing, mode)

    for scenario in ('normal', 'late', 'large', 'empty', 'control', 'handoff', 'stress', 'oversize', 'flush', 'flush-published'):
        reference = None
        modes = ['serial', 'async', 'thread-fail', 'alloc0', 'alloc1', 'alloc2', 'map-fail']
        # Creation faults already exercise the same serial fallback in normal.
        if scenario in ('large', 'stress', 'oversize', 'flush', 'flush-published'): modes = ['serial', 'async']
        if scenario == 'late': modes.append('late-map-fail')
        for mode in modes:
            output = run([writer, mode, scenario])
            assert b'PASS:' in output
            wave = work/'api.fst'
            raw = digest(wave)
            result = (raw, decode(wave))
            if reference is None: reference = result
            assert result == reference, (scenario, mode)

print('PASS: FST background traces match serial; ownership, copies, limits, metadata and fallback')
