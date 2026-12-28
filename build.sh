#!/bin/bash

compiler="clang"

includes="-Iinclude"
# _FORTIFY_SOURCE needs optimisation: at -O0 it silently does nothing
flags="-std=c17 -Wall -Wextra -Werror -Wshadow -Wconversion -Wsign-conversion -Wformat=2 -Wundef -Wstrict-prototypes -Werror -g -Og -D_FORTIFY_SOURCE=2"
defs="-DDEBUG"

sources="source/lexer.c source/parser.c source/ra_query_representation.c"
unity_src="test/Unity/src/unity.c"
bin="bin/ra"

mkdir -p bin

if [ "$1" = "test" ]; then
	includes="-Iinclude -Itest/Unity/src"
	sources="${sources} ${unity_src}"

	$compiler $flags $includes $sources test/test_lexer.c -o bin/test_lexer || exit 1
	$compiler $flags $includes $sources test/test_parser.c -o bin/test_parser || exit 1
	$compiler $flags $includes $sources test/test_spec_lexer.c -o bin/test_spec_lexer || exit 1
	$compiler $flags $includes $sources test/test_spec_parser.c -o bin/test_spec_parser || exit 1

	bin/test_lexer || exit 1
	bin/test_parser || exit 1
	bin/test_spec_lexer || exit 1
	bin/test_spec_parser || exit 1

	exit 0
elif [ "$1" = "coverage" ]; then
	includes="-Iinclude -Itest/Unity/src"
	out="bin/coverage"

	# Warnings are left to the other builds, so coverage still works while
	# there are warnings to fix
	coverage_flags="-std=c17 -w -g -O0 -fprofile-instr-generate -fcoverage-mapping"

	# Some systems only install these with a version suffix, e.g. llvm-cov-19
	version=$($compiler -dumpversion | cut -d. -f1)
	llvm_cov=$(command -v llvm-cov || command -v "llvm-cov-$version")
	llvm_profdata=$(command -v llvm-profdata || command -v "llvm-profdata-$version")
	if [ -z "$llvm_cov" ] || [ -z "$llvm_profdata" ]; then
		echo "llvm-cov and llvm-profdata are required (install llvm)"
		exit 1
	fi

	rm -rf "$out"
	mkdir -p "$out"

	failed=0
	objects=""
	for test_file in test/test_*.c; do
		name=$(basename "$test_file" .c)

		$compiler $coverage_flags $includes $sources $unity_src "$test_file" -o "$out/$name" || exit 1

		if ! LLVM_PROFILE_FILE="$out/$name.profraw" "$out/$name" > "$out/$name.log" 2>&1; then
			echo "$name failed, see $out/$name.log"
			failed=1
		fi

		# llvm-cov takes the first program as is, and the rest with -object
		if [ -z "$objects" ]; then
			objects="$out/$name"
		else
			objects="$objects -object $out/$name"
		fi
	done

	$llvm_profdata merge -sparse "$out"/*.profraw -o "$out/coverage.profdata" || exit 1

	$llvm_cov report $objects -instr-profile="$out/coverage.profdata" \
		-show-region-summary=false $sources || exit 1
	$llvm_cov show $objects -instr-profile="$out/coverage.profdata" \
		-format=html -show-branches=count -output-dir="$out/html" $sources || exit 1

	echo
	echo "Line by line report: $out/html/index.html"
	exit $failed
elif [ -n "$1" ]; then
	echo "Usage: $0 [test|coverage]"
	echo "  test       - Build and run all tests"
	echo "  coverage   - Run all tests and report which code they cover"
	echo "  <empty>    - Build the main executable"
	exit 1
fi

sources="$sources source/main.c"
$compiler $flags $includes $defs $sources -o $bin
if [ $? -ne 0 ]; then
	echo "Build failed"
	exit 1
fi
