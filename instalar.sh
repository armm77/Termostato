#!/bin/sh
# sudo ./instalar.sh   (despues de ./compilar.sh)
set -e
cd "$(dirname "$0")"
[ "$(id -u)" = 0 ] || { echo "Ejecuta: sudo ./instalar.sh"; exit 1; }
[ -x Producto/termostatod ] || { echo "Primero: ./compilar.sh"; exit 1; }
S=local.termostato.servicio; M=local.termostato.menu
U=$(stat -f %u /dev/console)
launchctl bootout system/$S 2>/dev/null || true
[ "$U" = 0 ] || launchctl bootout gui/$U/$M 2>/dev/null || true
sleep 1
mkdir -p /usr/local/libexec
install -o root -g wheel -m 755 Producto/termostatod /usr/local/libexec/termostatod
rm -rf /Applications/Termostato.app
cp -R Producto/Termostato.app /Applications/
chown -R root:wheel /Applications/Termostato.app
install -o root -g wheel -m 644 Instalar/$S.plist /Library/LaunchDaemons/
install -o root -g wheel -m 644 Instalar/$M.plist /Library/LaunchAgents/
launchctl bootstrap system /Library/LaunchDaemons/$S.plist
[ "$U" = 0 ] || launchctl bootstrap gui/$U /Library/LaunchAgents/$M.plist
echo "Instalado."
