from common import Journal, Toolchain, has_concretization_warning, run_klee_test, test_parser
from test_file_superset import extract_existing_test_inputs, extract_generated_test_inputs


def main() -> None:
    args = test_parser(__doc__, 'cpp test from test/symbolic').parse_args()

    test_file = args.test_file.resolve()
    stem = test_file.stem
    tools = Toolchain(args.klee_home)
    journal = Journal('test-file-' + stem)

    result = run_klee_test(journal, tools, test_file, args.klee_timeout,
                           skip_build=args.skip_build)

    if has_concretization_warning(result.log):
        raise SystemExit(f'{stem}: BLOCKED, KLEE silently concretized symbolic values; see {result.log_path}')

    if result.rc != 0:
        raise SystemExit(f'{stem}: BLOCKED, KLEE exited {result.rc}; see {result.log_path}')

    existing = extract_existing_test_inputs(test_file)
    generated = extract_generated_test_inputs(result.output_dir)

    missing = sorted(generated - existing, key=lambda row: row.values)
    if missing:
        print(f'{test_file}: {len(existing)} SUITE_INPUT rows, {len(generated)} KLEE-generated rows')
        print(f'Following inputs are absent from SUITE_INPUT:')
        for row in missing:
            fields = ', '.join(f'0x{value:016x}' for value in row.values)
            print(f'    {{{fields}}},')
        raise SystemExit(f'{stem}: BLOCKED, generated corpus not covered by INPUT')

    print(f'PASS {stem}', flush=True)


if __name__ == '__main__':
    main()
