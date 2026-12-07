#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
fixture="$PWD/build/tls-fixture"
mkdir -p "$fixture"
export WINEPREFIX=${WINEPREFIX:-$PWD/build/wine-prefix}
export WINEDEBUG=-all
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj '/CN=RetroCord test root' -keyout "$fixture/ca.key" -out "$fixture/ca.pem" > "$fixture/openssl.log" 2>&1
openssl req -newkey rsa:2048 -nodes -subj '/CN=localhost' -keyout "$fixture/server.key" -out "$fixture/server.csr" >> "$fixture/openssl.log" 2>&1
printf 'subjectAltName=DNS:localhost\nkeyUsage=digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\nbasicConstraints=CA:FALSE\n' > "$fixture/extensions"
openssl x509 -req -in "$fixture/server.csr" -CA "$fixture/ca.pem" -CAkey "$fixture/ca.key" -CAcreateserial -days 2 -extfile "$fixture/extensions" -out "$fixture/server.pem" >> "$fixture/openssl.log" 2>&1
openssl x509 -req -in "$fixture/server.csr" -CA "$fixture/ca.pem" -CAkey "$fixture/ca.key" -CAcreateserial -days -1 -extfile "$fixture/extensions" -out "$fixture/expired.pem" >> "$fixture/openssl.log" 2>&1
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj '/CN=Unrelated root' -keyout "$fixture/unrelated.key" -out "$fixture/unrelated.pem" >> "$fixture/openssl.log" 2>&1
# Reproduce an appended cross-signed CA whose issuer is not in the trust file.
openssl req -new -key "$fixture/ca.key" -subj '/CN=RetroCord test root' -out "$fixture/ca.csr" >> "$fixture/openssl.log" 2>&1
printf 'basicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign,cRLSign\nsubjectKeyIdentifier=hash\nauthorityKeyIdentifier=keyid,issuer\n' > "$fixture/ca-extensions"
openssl x509 -req -in "$fixture/ca.csr" -CA "$fixture/unrelated.pem" -CAkey "$fixture/unrelated.key" -CAcreateserial -days 2 -extfile "$fixture/ca-extensions" -out "$fixture/ca-cross.pem" >> "$fixture/openssl.log" 2>&1
cat "$fixture/server.pem" "$fixture/ca-cross.pem" > "$fixture/cross-chain.pem"
rm -f "$fixture/port"
node tests/tls_fixture.js "$fixture/server.key" "$fixture/server.pem" "$fixture/expired.pem" "$fixture/cross-chain.pem" "$fixture/port" > "$fixture/server.log" 2>&1 &
peer=$!
trap 'kill "$peer" 2>/dev/null || true; wait "$peer" 2>/dev/null || true' EXIT
for ((attempt=0;attempt<100;attempt++)); do [[ ! -s "$fixture/port" ]] || break; sleep 0.05; done
[[ -s "$fixture/port" ]]
read -r port expired_port stalled_port cross_port gateway_port file_port oauth_port < <(node -e 'const p=JSON.parse(require("fs").readFileSync(process.argv[1],"utf8"));console.log(p.valid,p.expired,p.stalled,p.cross,p.gateway,p.files,p.oauth)' "$fixture/port")
timeout 60s wine dist/release/RetroCord.exe --self-test
timeout 30s wine dist/debug/RetroCord.exe --self-test
# Absolute Unix paths must be converted for the test executable's Windows CRT.
ca=$(winepath -w "$fixture/ca.pem")
unrelated=$(winepath -w "$fixture/unrelated.pem")
missing=$(winepath -w "$fixture/missing.pem")
timeout 30s wine build/tests/tls-probe.exe 127.0.0.1 localhost "$port" "$ca"
timeout 30s wine build/tests/tls-probe.exe 127.0.0.1 localhost "$cross_port" "$ca"
echo 'TLS alternate trusted path passed with an appended cross-signed CA.'
for invalid in wrong-host wrong-root missing-root expired-certificate; do
 case $invalid in
  wrong-host) name=wrong.invalid; trust=$ca;;
  wrong-root) name=localhost; trust=$unrelated;;
  missing-root) name=localhost; trust=$missing;;
  expired-certificate) name=localhost; trust=$ca;;
 esac
 test_port=$port; [[ $invalid != expired-certificate ]] || test_port=$expired_port
 set +e
 timeout 30s wine build/tests/tls-probe.exe 127.0.0.1 "$name" "$test_port" "$trust"
 result=$?
 set -e
 if [[ $result != 1 ]]; then echo "Expected TLS rejection for $invalid, got $result" >&2; exit 1; fi
 echo "TLS rejection passed: $invalid"
done
timeout 30s wine build/tests/tls-probe.exe --cancel 127.0.0.1 localhost "$stalled_port" "$ca"
timeout 30s wine build/tests/gateway-test.exe "$gateway_port" "$ca"
timeout 30s wine build/tests/tls-probe.exe --files "$file_port" "$ca"
timeout 30s wine build/tests/core-test.exe
timeout 30s wine build/tests/ui-test.exe
timeout 30s wine build/tests/ui-test.exe --preview
timeout 30s wine build/tests/ui-test.exe --oauth "$oauth_port" "$ca"
echo 'Wine transport and UI tests passed (not an XP/7 operating-system test).'
