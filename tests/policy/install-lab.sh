#!/usr/bin/env bash
# Ubuntu 24.04 hosted runners only. These jobs need no third-party feeds.
set -euo pipefail
sources=/etc/apt/sources.list.d/ubuntu.sources
if [[ ! -s $sources ]]; then sources=/etc/apt/sources.list; fi
test -s "$sources"
opts=(-o "Dir::Etc::sourcelist=$sources" -o Dir::Etc::sourceparts=- -o Acquire::Retries=3)
sudo apt-get "${opts[@]}" update -qq
sudo apt-get "${opts[@]}" install -y --no-install-recommends "$@"
