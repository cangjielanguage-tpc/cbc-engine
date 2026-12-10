import re
from pathlib import Path

from common import Journal, Toolchain, has_concretization_warning, run_klee_test, test_parser

NEGATIVE_TESTS_DIR = Path(__file__).resolve().parents[1] / 'negative-tests'


def main() -> int:
    args = test_parser(__doc__, 'cpp test from test/klee/negative-tests').parse_args()

    test_file = args.test_file.resolve()
    stem = test_file.stem
    regex_file = NEGATIVE_TESTS_DIR / (stem + '.cpp.expected.fail.regex')
    if not regex_file.is_file():
        raise SystemExit(f'{test_file}: no expected.fail.regex data file {regex_file.name}')

    tools = Toolchain(args.klee_home)
    journal = Journal('negative')

    result = run_klee_test(journal, tools, test_file, args.klee_timeout,
                           skip_build=args.skip_build)

    expected_regex = regex_file.read_text().strip()

    if bool(re.search(expected_regex, result.log)):
        print(f'{stem}: SUCCESS, expected error happened', flush=True)
        return 0

    if has_concretization_warning(result.log):
        print(f'{stem}: FAILURE, concretization happened', flush=True)
        return 1

    if result.rc == 0:
        print(f'{stem}: UNEXPECTED, should fail with non-zero exit code', flush=True)
        return 1

    print(f'{stem}: FAILURE, cannot find expected error in stdout', flush=True)
    return 1


if __name__ == '__main__':
    raise SystemExit(main())
