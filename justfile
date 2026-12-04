set shell := ["bash", "-euo", "pipefail", "-c"]
dyn := env('DYN', 'dyn')

build:
    mkdir -p build
    {{dyn}} build dyn --release --output build/dcf
    cc -std=c99 -Wall -Wextra -Wpedantic -Werror -O2 -o build/dcf-c c/dcf_tool.c -lm

test: build
    python3 tests/run.py build/dcf
    python3 tests/run.py build/dcf-c
    python3 tests/tools.py build/dcf build/dcf-c
    {{dyn}} test dyn
    cc -std=c99 -Wall -Wextra -g -fsanitize=address,undefined -o build/test-resolve c/test_resolve.c -lm
    build/test-resolve

differential: build
    python3 tests/differential.py build/dcf build/dcf-c 3000

site:
    mkdir -p build
    {{dyn}} build site --release --output build/dcf-site
    build/dcf-site . build/site

test-site:
    python3 tests/site.py
