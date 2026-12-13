#!/usr/bin/env bash
# Makes the local server's TLS certificate on Linux / Steam Deck (what make_server_cert.ps1 and the launcher do on
# Windows): mod/server/CSNZ_Server/bin/Data/Certs/server-cert.pem and server-key.pem, self-signed for "localhost", made
# on this PC and never shipped. Nothing happens if they're already there. Needs openssl (SteamOS has it).
# Usage:  bash mod/tools/linux/make_server_cert.sh
set -o errexit -o nounset -o pipefail

dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/server/CSNZ_Server/bin/Data/Certs"
cert="$dir/server-cert.pem"
key="$dir/server-key.pem"
if [[ -f "$cert" && -f "$key" ]]; then
    echo "The server's certificate is already there: $dir"
    exit 0
fi
mkdir -p "$dir"
umask 077
tmp="$(mktemp "$dir/key.XXXXXX")"
trap 'rm -f "$tmp"' EXIT
# the same certificate as the launcher's: RSA 2048, SHA-256, CN=localhost, 20 years
openssl req -x509 -newkey rsa:2048 -sha256 -days 7300 -nodes -subj /CN=localhost -keyout "$tmp" -out "$cert" 2>/dev/null
# the key as PKCS#1 ("BEGIN RSA PRIVATE KEY"), as the launcher writes it (OpenSSL 3 writes PKCS#8 unless told otherwise)
openssl rsa -in "$tmp" -traditional -out "$key" 2>/dev/null || openssl rsa -in "$tmp" -out "$key" 2>/dev/null
echo "Made the local server's certificate (self-signed, this PC only): $dir"
