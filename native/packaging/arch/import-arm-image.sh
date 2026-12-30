#!/bin/bash
# Creates a Docker image from the files that Arch Linux ARM publishes, and prints its name
set -euo pipefail

cd "$(dirname "$(readlink -f "$0")")"

image=openmpt-archlinuxarm:latest
if [ -n "${FRESH:-}" ] || ! docker image inspect "$image" > /dev/null 2>&1; then
	folder=$(mktemp -d)
	trap 'rm -rf "$folder"' EXIT
	# There is no encrypted download, so the signature matters
	for file in ArchLinuxARM-aarch64-latest.tar.gz{,.sig}; do
		curl -fsSL --retry 5 -o "$folder/$file" "http://os.archlinuxarm.org/os/$file"
	done
	mkdir -m 700 "$folder/gnupg"
	gpg --homedir "$folder/gnupg" --batch --quiet --import archlinuxarm.asc >&2
	gpg --homedir "$folder/gnupg" --batch --verify "$folder/ArchLinuxARM-aarch64-latest.tar.gz"{.sig,} >&2
	docker import --platform linux/arm64 -c 'CMD ["/bin/bash"]' "$folder/ArchLinuxARM-aarch64-latest.tar.gz" "$image" >&2
fi
echo "$image"
