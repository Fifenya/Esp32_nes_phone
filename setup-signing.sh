#!/bin/sh
# Один раз: создаёт ключ подписи и кладёт его в секреты репозитория (нужны keytool, openssl, gh).
set -e
[ -e nes.keystore ] && { echo "nes.keystore уже есть — не перезаписываю"; exit 1; }
PASS=$(openssl rand -hex 16)
keytool -genkeypair -keystore nes.keystore -alias nes -keyalg RSA -keysize 2048 \
  -validity 10000 -storepass "$PASS" -keypass "$PASS" -dname "CN=NES Pad"
echo "$PASS" > nes.keystore.pass
base64 < nes.keystore | tr -d '\n' | gh secret set KEYSTORE_B64
printf %s "$PASS" | gh secret set KEYSTORE_PASSWORD
echo "Готово. Сохраните nes.keystore и nes.keystore.pass в надёжном месте."
