#!/bin/sh
# Build in WSL (Ubuntu with clang 18, python3-pil, python3-numpy, the PS5 payload SDK in /opt/ps5-payload-sdk):
#   wsl -d Ubuntu-24.04 -- sh wsl-build.sh [test release check ...]
# FRUITBASKET: FruitBasket's source (v0.3.3), by default the fruitbasket-v0.3.3-official folder next to this one.
cd "$(dirname "$0")" || exit 1
export PS5_PAYLOAD_SDK="${PS5_PAYLOAD_SDK:-/opt/ps5-payload-sdk}"
export FRUITBASKET="${FRUITBASKET:-$(cd .. && pwd)/fruitbasket-v0.3.3-official}"
for t in "${@:-all}"; do make -j"$(nproc)" "$t" || exit 1; done
