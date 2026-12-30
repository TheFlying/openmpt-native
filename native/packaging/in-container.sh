#!/bin/bash
# Runs inside the container started by build.sh: /src is the repository, /out receives the package.
set -euo pipefail

export COMMIT VERSION REVISION
COMMIT=$(git -C /src rev-parse HEAD)
VERSION=$(git -C /src show "$COMMIT:common/versionNumber.h" | awk '/define VER_(MAJORMAJOR|MAJOR|MINOR|MINORMINOR) /{v = v (v ? "." : "") $3} END {printf "%s", v}')
REVISION=r$(git -C /src rev-list --count "$COMMIT").g$(git -C /src rev-parse --short=9 "$COMMIT")

# Only the committed files, so that the result does not depend on what else is in the folder
work=/tmp/work
mkdir -p "$work/source"
git -C /src archive "$COMMIT" | tar -x -C "$work/source"
cd "$work"

# Usage: install_program <folder> [cmake options]
install_program() {
	local folder=$1
	shift
	cmake -S source/native -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib -DNATIVE_TESTS=OFF "$@"
	cmake --build build -j "$JOBS"
	DESTDIR=$folder cmake --install build --strip
}

. "source/native/packaging/$1/build.sh"
