# Termostato

Menu bar application and service for **Intel** Macs that keeps the CPU below the
temperature you choose. The interface is in Spanish.

- Shows the CPU temperature in the menu bar and, in the menu, the GPU, the fans
  and the rest of the sensors.
- A slider sets the limit, from 50 to 95 °C.
- The control is a system service: it starts with macOS, before anyone logs in.
- If the fans at full speed are not enough, it turns on the Low Power Mode of
  macOS until the Mac is idle again. This can be switched off in the menu.
- If a sensor stops answering, or the service stops, the fans go back to macOS.

Tested only on a MacBook Pro 16" 2019 (MacBookPro16,1, i9-9980HK) with macOS 26.
It does not work on Apple silicon.

## Install

It needs the command line tools of Xcode (`xcode-select --install`).

    git clone https://github.com/armm77/Termostato.git
    cd Termostato
    ./compilar.sh
    sudo ./instalar.sh

**Termostato** appears in the Applications folder and in the menu bar.

Do not control the fans with another program at the same time. With FileVault on,
the service cannot run until the disk is unlocked with the password.

## Uninstall

Choose *Desinstalar Termostato…* in its menu, or run `sudo ./desinstalar.sh`.
Do not just drag it to the Trash: the service would keep running.

## How it works

`termostatod` reads the sensors every two seconds, moves the fans through
AppleSMC and listens on `/var/run/termostato.sock`, where only administrators can
change the settings. It writes to `/var/log/termostato.log`.

    /usr/local/libexec/termostatod --leer      # current readings
    /usr/local/libexec/termostatod --claves    # every temperature and fan key

`Pruebas` has a simulated CPU that tests the control without touching a Mac:

    cc -o simula Pruebas/simula.c Fuente/control.c && ./simula

## License

GNU General Public License, version 2. The access to AppleSMC and the names of the
sensors are adapted from [Stats](https://github.com/exelban/stats), by Serhiy
Mytrovtsiy, under the MIT license (`Licencias/Stats-MIT.txt`).
