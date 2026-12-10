"""Run all KLEE symbolic tests in parallel."""
import argparse
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
UTILS = Path(__file__).resolve().parent / 'utils'


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--klee-home', required=True, type=Path,
                        help='prebuilt KLEE bundle directory (see test/klee/README.md)')
    parser.add_argument('--klee-timeout-per-test', type=int, default=80,
                        help='wall limit in seconds for one KLEE run (default: %(default)s)')
    parser.add_argument('-j', '--jobs', type=int, default=os.cpu_count(),
                        help='parallel test count (default: %(default)s)')
    parser.add_argument('--enable-negative-tests', action='store_true',
                        help='also run negative controls from test/klee/negative-tests '
                             '(default: off)')
    return parser.parse_args()


@dataclass(frozen=True)
class Task:
    runner: Path
    test_file: Path
    klee_home: Path
    timeout: int
    skip_build: bool


@dataclass(frozen=True)
class TaskResult:
    stem: str
    verdict: str
    rc: int
    seconds: float


def ord_runner() -> str:
    return UTILS / 'run_test.py'


def neg_runner() -> str:
    return UTILS / 'run_negative_test.py'


def discover(enable_negative: bool) -> list[tuple[Path, Path]]:
    desc = [
             (True           , ord_runner(), 'test/symbolic'           ),
             (enable_negative, neg_runner(), 'test/klee/negative-tests')
    ]

    return [  (runner, test_file)
              for enabled, runner, source in desc if enabled
              for test_file in sorted((ROOT / source).rglob('*.cpp'))
    ]


def run_one(task: Task) -> TaskResult:
    argv = [sys.executable  , str(task.runner),
            '--test-file'   , str(task.test_file),
            '--klee-home'   , str(task.klee_home),
            '--klee-timeout', str(task.timeout)]

    if task.skip_build:
        argv.append('--skip-build')

    start = time.monotonic()
    proc = subprocess.run(argv, cwd=ROOT, capture_output=True, text=True)
    seconds = time.monotonic() - start
    lines = [line.strip() for line in (proc.stdout + '\n' + proc.stderr).splitlines()
             if line.strip()]
    verdict = lines[-1] if lines else '(no output)'
    return TaskResult(stem=task.test_file.stem, verdict=verdict,
                      rc=proc.returncode, seconds=round(seconds, 1))


def main() -> int:
    args = parse_args()
    klee_home = args.klee_home.resolve()

    def make_task(r, f, skip):
        return Task(runner=r, test_file=f, klee_home=klee_home, timeout=args.klee_timeout_per_test, skip_build=skip)

    runner_test_pairs = discover(args.enable_negative_tests)

    warmup_file = ROOT / 'test/klee/negative-tests/null_deref.cpp'
    warmup_task = make_task(
                      r=neg_runner(), 
                      f=warmup_file,
                      skip=False)                 # will actually build all dependencies with KLEE
    rest_tasks  = [make_task(r=r, f=f, skip=True) # subsequent tasks may reuse cmake cache
                   for r, f in runner_test_pairs if f != warmup_file]

    N = len(rest_tasks) + 1

    print(f'== {N} tests, -j{args.jobs}, '
          f'timeout {args.klee_timeout_per_test}s per test', flush=True)

    results = []
    with ThreadPoolExecutor(max_workers=1) as pool:
        # avoiding concurrent cmake build, first task scheduled on single worker
        # as soon as first task ready (cache built) -- set larger parallelism
        warmup_future = pool.submit(run_one, warmup_task)
        warmup_future.result()
        pool._max_workers = args.jobs

        rest_futures = [ pool.submit(run_one, task) for task in rest_tasks ]
        for done, future in enumerate(as_completed([warmup_future] + rest_futures), start=1):
            result = future.result()
            results.append(result)
            status = 'ok' if result.rc == 0 else 'FAIL'
            print(f'[{done}/{N}] {status} {result.stem} ({result.seconds:.1f}s) :: {result.verdict}', flush=True)


    failed = sorted((result.stem, result.verdict) for result in results if result.rc != 0)
    print(f'== {N - len(failed)}/{N} passed', flush=True)
    for stem, verdict in failed:
        print(f'FAIL {stem}: {verdict}', flush=True)
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
