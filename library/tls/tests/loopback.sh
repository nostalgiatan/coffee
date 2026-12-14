#!/usr/bin/env bash
# Run the supplied absolute test command from a private fixture directory.
set -euo pipefail
umask 077
if (( $# == 0 )); then set -- "$PWD/bin"; fi
dir=$(mktemp -d "$PWD/tls.XXXXXXXX")
trap 'rm -rf -- "$dir"' EXIT
cd "$dir"
mkdir empty
export SSL_CERT_FILE="$dir/ca.pem" SSL_CERT_DIR="$dir/empty"

new_key=(-newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -noenc -sha256)
for root in ca other; do
    openssl req -x509 "${new_key[@]}" -days 1 -subj "/CN=Coffee test $root" \
        -addext 'basicConstraints=critical,CA:TRUE' -addext 'keyUsage=critical,keyCertSign' \
        -keyout "$root.key" -out "$root.pem"
done
openssl req -new "${new_key[@]}" -subj "/CN=Coffee intermediate" -keyout issuer.key -out issuer.csr
cat > issuer.ext <<'EXT'
basicConstraints=critical,CA:TRUE,pathlen:0
keyUsage=critical,keyCertSign
EXT
openssl x509 -req -in issuer.csr -CA ca.pem -CAkey ca.key -set_serial 41 \
    -days 1 -sha256 -extfile issuer.ext -out issuer.pem
openssl req -new "${new_key[@]}" -subj '/CN=wrong.test' -keyout server.key -out server.csr
cat > leaf.ext <<'EXT'
basicConstraints=critical,CA:FALSE
keyUsage=critical,digitalSignature
extendedKeyUsage=serverAuth
subjectAltName=DNS:coffee.test,IP:127.0.0.1
EXT
openssl x509 -req -in server.csr -CA issuer.pem -CAkey issuer.key -set_serial 42 \
    -days 1 -sha256 -extfile leaf.ext -out leaf.pem
cat leaf.pem issuer.pem > server.pem
"$@" --loopback
