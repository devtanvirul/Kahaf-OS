#!/usr/bin/env bash
# The two tools of pack.mjs, in the versions and with the hashes named here.
# For the computer that builds the package. Nothing of them goes on the router.
set -euo pipefail
cd "$(dirname "$0")"
npm ci --ignore-scripts --no-audit --no-fund --silent
python3 -m pip install --quiet --no-deps --only-binary :all: --require-hashes -r requirements.txt
