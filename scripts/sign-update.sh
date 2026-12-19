#!/usr/bin/env bash
# Sign a release ZIP for the console's auto-updater.
#
#   SMW_UPDATE_KEY=/path/to/smw-update-signing-key.pem scripts/sign-update.sh <zip>
#
# The updater verifies the signature over SHA-256 of the ZIP with the public key
# embedded in ps5/ps5_update_sig.c (docs/smw-update-key.pub).  Keep the private
# key off GitHub and backed up.  The signature is written beside the ZIP as
# <zip>.ed25519.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
zip=${1:?"usage: $0 <release.zip>"}
key=${SMW_UPDATE_KEY:-}
[ -n "$key" ] || { echo "set SMW_UPDATE_KEY to the private update key" >&2; exit 2; }
[ -f "$zip" ] || { echo "no such file: $zip" >&2; exit 2; }
[ -f "$key" ] || { echo "no such key: $key" >&2; exit 2; }
[ -f "$root/docs/smw-update-key.pub" ] || { echo "missing public update key" >&2; exit 2; }
tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT
openssl dgst -sha256 -binary "$zip" > "$tmp"
openssl pkeyutl -sign -inkey "$key" -rawin -in "$tmp" -out "$zip.ed25519"
openssl pkeyutl -verify -pubin -inkey "$root/docs/smw-update-key.pub" -rawin -in "$tmp" -sigfile "$zip.ed25519" >/dev/null
echo "signed: $zip.ed25519"
