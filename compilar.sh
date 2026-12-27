#!/bin/sh
# Compila en "Producto". Necesita las herramientas de Xcode (xcode-select --install).
set -e
cd "$(dirname "$0")"
F="-Wall -Wextra -O2 -mmacosx-version-min=11.0"
A=Producto/Termostato.app/Contents
rm -rf Producto
mkdir -p $A/MacOS $A/Resources Producto/Termostato.iconset
clang $F -o Producto/termostatod Fuente/termostatod.c Fuente/control.c Fuente/smc.c -framework IOKit
clang $F -Wno-unused-parameter -fobjc-arc -o $A/MacOS/Termostato Fuente/Termostato.m -framework Cocoa
clang $F -fobjc-arc -o Producto/icono Instalar/icono.m -framework Cocoa
Producto/icono Producto/Termostato.iconset
iconutil -c icns -o $A/Resources/Termostato.icns Producto/Termostato.iconset
rm -rf Producto/icono Producto/Termostato.iconset
cp desinstalar.sh $A/Resources/
cp Instalar/Info.plist $A/
codesign -s - Producto/termostatod
codesign -s - Producto/Termostato.app
