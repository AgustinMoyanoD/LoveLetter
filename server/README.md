# Servidor WebSocket para LoveLetter

Este servidor liviano conecta dos clientes de **LoveLetter** que ingresen el mismo código de 4 letras desde redes distintas. No guarda cartas ni lee su contenido: solo reenvía los paquetes binarios entre los dos participantes de la sala.

## Cómo alojarlo gratis en Render.com (en 2 minutos)
1. Subí este repositorio a GitHub.
2. Entrá a [render.com](https://render.com) -> **New +** -> **Blueprint** (o **Web Service** apuntando al repositorio, con **Root Directory** = `server`, **Build Command** = `npm install`, **Start Command** = `npm start`, plan **Free**).
3. Render te dará una URL HTTPS, por ejemplo:
   `https://loveletter-relay.onrender.com`
4. En cada PC, agregá una línea en `%APPDATA%\LoveLetter\profile.cfg`:
   ```ini
   server_url=wss://loveletter-relay.onrender.com
   ```
   *(Si `server_url` no está configurado, LoveLetter usa automáticamente la red local LAN por UDP).*

## Prueba local rápida con Node.js
```bash
cd server
npm install
npm start
```
Y en `%APPDATA%\LoveLetter\profile.cfg`:
```ini
server_url=ws://localhost:8080
```
