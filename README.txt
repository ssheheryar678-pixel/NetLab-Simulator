NetLab Simulator - Sheheryar Muzaffar (251201030)

RUN (64-bit Windows): double-click NetLabSimulator.exe. No installation needed.

BUILD FROM SOURCE (MinGW-w64), in this folder:
  windres app.rc app.o
  g++ main.cpp app.o -o NetLabSimulator.exe -std=c++17 -mwindows -lgdi32 -lgdiplus -lcomdlg32 -static

CODE
  backend.h         network model, algorithms, protocols, commands (no Windows code)
  main.cpp          frontend: window, drawing, menus, mouse and keyboard
  backend_test.cpp  tests the backend alone: g++ -std=c++17 backend_test.cpp -o test

USE
  Guide button: six-step tour.   F1: help.
  Click empty space: add device. Click two devices: cable them. Drag: move.
  Double-click: configure.       Right-click: action menu.
  Shift+click: source.           Ctrl+click: destination.

COMMANDS
  ping A B, traceroute A B, ospf
  connect A B ms, disconnect A B, cable A B straight|cross|auto
  show devices, show ip route A, show ip int A, show arp A, show mac-table SW
  shutdown A, no shutdown A, rename OLD NEW
  deny ROUTER SOURCE, permit ROUTER SOURCE, undo, clear, clear arp
  mst, weak, backup, pingall, compare   (also in the Analyse menu)

LIMITS: a teaching simulator. ARP and OSPF are simplified; no VLANs or DHCP.
