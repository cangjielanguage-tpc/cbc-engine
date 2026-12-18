import argparse
import json
import os
import shlex
import subprocess
import time
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / 'output/verification/klee'
BUILD = ROOT / 'output/klee_build'


@dataclass(frozen=True)
class Toolchain:
    klee_home: Path

    @property
    def klee(self) -> Path:
        return self.klee_home / 'bin/klee'

    @property
    def llvm_bin(self) -> Path:
        return self.klee_home / 'llvm/bin'

    @property
    def libcxx(self) -> Path:
        return self.klee_home / 'libcxx'

    @property
    def runtime(self) -> Path:
        return self.klee_home / 'runtime'

    @property
    def libm(self) -> Path:
        return self.klee_home / 'uclibc/libm.a'

    @property
    def ld_library_path(self) -> str:
        return f'{self.klee_home / "llvm/lib"}:{self.klee_home / "lib"}'

    @property
    def klee_env(self) -> dict[str, str]:
        return {'LD_LIBRARY_PATH': self.ld_library_path,
                'KLEE_RUNTIME_LIBRARY_PATH': str(self.runtime)}

    def klee_argv(self, output_dir: Path, bitcode: Path) -> list[str]:
        return [str(self.klee),
                '--libc=uclibc',
                '--libcxx',
                f'--link-llvm-lib={self.libm}',
                '--external-calls=none',
                '--exit-on-error',
                '--ubsan-runtime',
                f'--output-dir={output_dir}',
                str(bitcode)]


def build_if_needed(journal: 'Journal', tools: Toolchain) -> None:
    journal.command(label='cmake-configure',
                    argv=['cmake', '-G', 'Ninja',
                          '-S', str(ROOT / 'test/klee'), '-B', str(BUILD),
                          f'-DCMAKE_C_COMPILER={tools.llvm_bin / "clang"}',
                          f'-DCMAKE_CXX_COMPILER={tools.llvm_bin / "clang++"}',
                          f'-DCBC_KLEE_HOME={tools.libcxx.parent}'],
                    environment={'LD_LIBRARY_PATH': tools.ld_library_path})

    journal.command(label='cmake-build',
                    argv=['cmake', '--build', str(BUILD)],
                    environment={'LD_LIBRARY_PATH': tools.ld_library_path})


def module_path(test_file: Path) -> Path:
    module = BUILD / 'bc/module' / test_file.relative_to(ROOT).with_suffix('.bc')
    if not module.is_file():
        raise SystemExit(f'{test_file} is not built by test/klee/CMakeLists.txt')
    return module


def has_concretization_warning(log: str) -> bool:
    CONCRETIZATION_MARKERS = (
        'silently concretizing',
        'concretized symbolic size',
    )
    return any(marker in log for marker in CONCRETIZATION_MARKERS)


def test_parser(description: str, test_file_help: str) -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=description,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--test-file', required=True, type=Path,
                        help=test_file_help)
    parser.add_argument('--klee-home', required=True, type=Path,
                        help='prebuilt KLEE bundle directory (see test/klee/README.md)')
    parser.add_argument('--klee-timeout', type=int, default=80,
                        help='wall limit in seconds for one KLEE run')
    parser.add_argument('--skip-build', action='store_true',
                        help='reuse output/klee_build as-is instead of reconfiguring/rebuilding')
    return parser


class Journal:

    def __init__(self, prefix: str) -> None:
        directory = OUT / f'{prefix}-{time.strftime("%Y%m%d-%H%M%S")}-{os.getpid()}'
        directory = directory.resolve()
        directory.mkdir(parents=True)
        self.directory = directory

    def log_path(self, label: str) -> Path:
        return self.directory / (label + '.log')

    def command(self, label: str, argv: list[str], environment: dict[str, str],
                expected: int | None = 0, timeout: int = 90
                ) -> tuple[int, Path]:
        log_path = self.log_path(label)
        if log_path.exists():
            raise SystemExit(f'Refusing to overwrite evidence: {log_path}')

        start = time.monotonic()
        timed_out = False
        env = {**os.environ, **environment}
        with log_path.open('w') as output:
            output.write(f'$ {shlex.join(argv)}\n'); output.flush()
            try:
                result = subprocess.run(argv, cwd=ROOT, env=env, stdout=output,
                                        stderr=subprocess.STDOUT, timeout=timeout)
                rc = result.returncode
            except subprocess.TimeoutExpired:
                rc, timed_out = None, True

        record = dict(step=label, argv=argv, returncode=rc,
                      seconds=round(time.monotonic() - start, 3),
                      timeout=timed_out)
        record_json = json.dumps(record)

        with (self.directory / 'commands.jsonl').open('a') as journal:
            journal.write(record_json + '\n')

        print(record_json, flush=True)

        if timed_out:
            raise SystemExit(f'{label} timed out; see {log_path}')

        if (expected is not None) and rc != expected:
            raise SystemExit(f'{label} failed with rc = {rc} (expected = {expected}); see {log_path}')

        return rc, log_path

@dataclass(frozen=True)
class KleeRun:
    output_dir: Path
    rc: int
    log_path: Path

    @property
    def log(self) -> str:
        return self.log_path.read_text()


def run_klee_test(journal: Journal, tools: Toolchain, test_file: Path, timeout: int,
                  skip_build: bool = False) -> KleeRun:
    stem = test_file.stem
    if not skip_build:
        build_if_needed(journal, tools)
    file_suffix = stem + '.klee'
    klee_out = journal.directory / file_suffix

    rc, log_path = journal.command(label=file_suffix,
                                   argv=tools.klee_argv(klee_out, module_path(test_file)),
                                   environment=tools.klee_env,
                                   expected=None,
                                   timeout=timeout)

    return KleeRun(output_dir=klee_out, rc=rc, log_path=log_path)
