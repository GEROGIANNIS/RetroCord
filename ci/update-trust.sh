#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/trust-update
candidate=$(mktemp build/trust-update/bundle.XXXXXX)
trap 'rm -f "$candidate" "$candidate.sha256"' EXIT
curl --proto '=https' --tlsv1.2 --fail --show-error --silent --location --proto-redir '=https' https://curl.se/ca/cacert.pem -o "$candidate"
curl --proto '=https' --tlsv1.2 --fail --show-error --silent --location --proto-redir '=https' https://curl.se/ca/cacert.pem.sha256 -o "$candidate.sha256"
expected=$(awk 'NR==1 {print $1}' "$candidate.sha256")
[[ $expected =~ ^[[:xdigit:]]{64}$ ]]
actual=$(sha256sum "$candidate" | awk '{print $1}')
[[ $actual == "$expected" ]]
openssl crl2pkcs7 -nocrl -certfile "$candidate" -outform DER -out build/trust-update/bundle.p7b
count=$(grep -c '^-----BEGIN CERTIFICATE-----$' "$candidate")
[[ $count -gt 50 && $count -lt 500 ]]
cp "$candidate" trust/trust.pem
{
 printf 'Source: https://curl.se/ca/cacert.pem\nSHA-256: %s\nCertificates: %s\n' "$actual" "$count"
 printf 'Fetched UTC: '; date -u '+%Y-%m-%dT%H:%M:%SZ'
} > trust/provenance.txt
printf 'Validated %s certificates; review trust/trust.pem and provenance.txt before release.\n' "$count"
