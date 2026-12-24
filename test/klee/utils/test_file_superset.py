import re
import struct
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'output/klee_build'


@dataclass(frozen=True)
class KTest:
    name: str
    value_hex: str


def read_ktest_objects(path: Path) -> dict[str, KTest]:
    data = Path(path).read_bytes()
    if data[:5] != b'KTEST':
        raise ValueError('Not a KTEST file')

    offset = 5

    def integer() -> int:
        nonlocal offset
        value = struct.unpack_from('>I', data, offset)[0]
        offset += 4
        return value

    def blob() -> bytes:
        nonlocal offset
        size = integer()
        value = data[offset:offset + size]
        if len(value) != size:
            raise ValueError('Truncated KTEST object')

        offset += size
        return value

    version = integer()
    if version not in (1, 2, 3):
        raise ValueError(f'Unsupported KTEST version {version}')

    for _ in range(integer()):
        blob()

    if version >= 2:
        integer()
        integer()

    objects: dict[str, KTest] = {}
    for _ in range(integer()):
        name, value = blob().decode(), blob()
        if name in objects:
            raise ValueError(f'Duplicate KTEST object {name}')

        objects[name] = KTest(name=name, value_hex=value.hex())

    if offset != len(data):
        raise ValueError('Unexpected trailing KTEST bytes')

    return objects


@dataclass(frozen=True)
class Input:
    values: tuple[int, ...]


def extract_generated_test_inputs(ktest_directory: Path) -> set[Input]:
    rows = set()
    for path in sorted(ktest_directory.glob('*.ktest')):
        groups = {}

        for object_name, ktest in read_ktest_objects(path).items():
            prefix, dot, index = object_name.rpartition('.')
            if not dot or not index.isdigit():
                raise SystemExit(f'{path}: object {object_name!r} is not a '
                                 '<suite>.<test>.<index> operand name')
            groups.setdefault(prefix, {})[int(index)] = int.from_bytes(bytes.fromhex(ktest.value_hex), 'little')

        for test, positions in groups.items():
            sorted_positions = sorted(positions)
            expected_positions = list(range(len(positions)))
            if sorted_positions != expected_positions:
                raise SystemExit(f'{path}: {test} operand positions {sorted_positions} '
                                 f'are not contiguous from 0; seems that the test body never ran')
            rows.add(Input(tuple(groups[test][position] for position in expected_positions)))

    if not rows:
        raise SystemExit(f'no operand objects in {ktest_directory}')

    return rows


def extract_existing_test_inputs(test_file: Path) -> set[Input]:
    pp = BUILD / 'bc/pp' / test_file.resolve().relative_to(ROOT).with_suffix('.ii')
    if not pp.is_file():
        raise SystemExit(f'{pp} is not a file')

    source = pp.read_text()
    match = re.search(r'CBC_SUITE_ROWS\s*=\s*klee_test::ConcatRows\(', source)
    if not match:
        raise SystemExit(f'{test_file}: no SUITE_INPUT row table found')

    # Hex literals and commas contain no ';', so the table ends at the first one.
    block = source[match.end():source.index(';', match.end())]

    rows = set()
    expected_arity = None
    for group in re.findall(r'\{([^{}]*)\}', block):
        tokens = [t.strip() for t in group.split(',') if t.strip()]
        if not tokens:
            continue  # empty table: SUITE_INPUT() expands to ConcatRows({})

        if not all(re.fullmatch(r'0[xX][0-9A-Fa-f]+', t) for t in tokens):
            raise SystemExit(f'{test_file}: INPUT row must be plain 0x... fields: '
                             f'{{{group}}}')

        if expected_arity is None:
            expected_arity = len(tokens)
        elif len(tokens) != expected_arity:
            raise SystemExit(f'{test_file}: SUITE_INPUT arity mismatch: '
                             f'expected {expected_arity} fields, got {len(tokens)} in {{{group}}}')

        rows.add(Input(tuple(int(t, 16) for t in tokens)))

    return rows
