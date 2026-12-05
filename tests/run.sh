#!/bin/sh
# Runs inside the `test` container (see docker-compose.yml / Dockerfile.test).
set -eu
cd "$(dirname "$0")"
mkdir -p build
python3 -I ../tools/mk_vectors.py > build/mk_vectors.h
g++ -std=c++17 -Wall -Wextra -Werror -O1 \
  test_mk_crypt.cpp ../components/mould_king/mk_crypt.cpp ../components/mould_king/mk_telegram.cpp \
  -o build/test_mk_crypt
./build/test_mk_crypt
g++ -std=c++17 -Wall -Wextra -Werror -O1 \
  test_mapper.cpp ../components/mould_king/mapper.cpp \
  -o build/test_mapper
./build/test_mapper
