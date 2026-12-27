#!/bin/sh
# sudo ./desinstalar.sh   Devuelve los ventiladores a macOS y lo quita todo.
[ "$(id -u)" = 0 ] || { echo "Ejecuta: sudo ./desinstalar.sh"; exit 1; }
cd /
S=local.termostato.servicio
D="/Library/Application Support/Termostato"
U=$(stat -f %u /dev/console)
launchctl bootout system/$S 2>/dev/null
i=0
while pgrep -x termostatod >/dev/null && [ $i -lt 20 ]; do sleep 0.5; i=$((i + 1)); done
if [ -f "$D/consumo-anterior" ]; then
	echo "Aviso: revisa el modo de bajo consumo en Ajustes del Sistema > Batería."
fi
rm -f /Library/LaunchDaemons/$S.plist /Library/LaunchAgents/local.termostato.menu.plist
rm -f /usr/local/libexec/termostatod /var/log/termostato.log /var/run/termostato.sock
rm -rf /Applications/Termostato.app "$D"
echo "Desinstalado."
# Lo ultimo: esto cierra la aplicacion, que puede ser quien ha llamado aqui.
[ "$U" = 0 ] || launchctl bootout gui/$U/local.termostato.menu 2>/dev/null
exit 0
