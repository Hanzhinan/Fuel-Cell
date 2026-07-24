NTP012 UI Unified Package

Usage:
1. Double-click NTP012_Start.exe in this folder.
2. It starts NTP012_LocalService and ntp012_gateway by relative paths.
3. The desktop UI opens http://127.0.0.1:18080/ automatically.
4. The mobile web UI opens http://127.0.0.1:18080/#/mobile automatically.
5. The phone gateway API listens on http://127.0.0.1:8080/ and LAN IP:8080.

Directory layout:
- NTP012_Frontend\dist: built desktop and mobile web UI.
- NTP012_LocalService\NTP012_LocalService.exe: local web host and persistent file service.
- ntp012_gateway\NTP012Gateway.exe: phone HTTP gateway to COM/485/Modbus.

Keep these folders next to NTP012_Start.exe. The launcher uses relative paths only.
