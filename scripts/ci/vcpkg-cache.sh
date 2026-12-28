#!/usr/bin/env bash
# Names for the vcpkg binary cache that CI shares between the integration branch and pull requests.
#
#   vcpkg-cache.sh compiler <file>...          id of the compiler binaries
#   vcpkg-cache.sh pack <build-dir> <cache>    id of the packages this build installed
#
# vcpkg names each archive <ABI>.zip, where the ABI is the SHA-256 of the package's
# vcpkg_abi_info.txt and covers the port, triplet, toolchain and compiler binary.
# "pack" leaves only the archives of this build in <cache>. It prints nothing when the set is
# incomplete, so that a failed run never saves a partial cache.
set -euo pipefail

short_hash() { sha256sum | cut -c1-16; }

case "${1:-}" in
  compiler)
    shift
    cat -- "$@" | short_hash
    ;;
  pack)
    build="$2"
    cache="$3"
    # CMake writes build.ninja only after vcpkg has installed every package.
    if [[ ! -f "$build/build.ninja" ]]; then
      echo "vcpkg cache: configure did not finish, nothing to save" >&2
      exit 0
    fi

    abis="$(find "$build/vcpkg_installed" -path '*/share/*/vcpkg_abi_info.txt' -exec sh -c 'sha256sum < "$1"' _ {} \; | cut -c1-64 | sort -u)"
    if [[ -z "$abis" ]]; then
      echo "vcpkg cache: no installed packages found, nothing to save" >&2
      exit 0
    fi
    for abi in $abis; do
      if [[ ! -f "$cache/${abi:0:2}/$abi.zip" ]]; then
        echo "vcpkg cache: archive $abi is missing, nothing to save" >&2
        exit 0
      fi
    done

    while IFS= read -r archive; do
      name="$(basename "$archive" .zip)"
      grep -qx "$name" <<< "$abis" || rm -- "$archive"
    done < <(find "$cache" -type f -name '*.zip')

    echo "vcpkg cache: $(wc -l <<< "$abis") packages in this build" >&2
    short_hash <<< "$abis"
    ;;
  *)
    echo "usage: $0 compiler <file>... | pack <build-dir> <cache>" >&2
    exit 2
    ;;
esac
