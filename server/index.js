const http = require('http');
const { WebSocketServer } = require('ws');

const PORT = process.env.PORT || 8080;
const rooms = new Map();

const server = http.createServer((req, res) => {
  res.writeHead(200, { 'Content-Type': 'text/plain; charset=utf-8' });
  res.end('LoveLetter WebSocket Relay OK\n');
});

const wss = new WebSocketServer({ server });

wss.on('connection', (ws, req) => {
  const url = new URL(req.url || '/', `http://${req.headers.host || 'localhost'}`);
  const rawRoom = (url.searchParams.get('room') || '').toUpperCase().replace(/[^A-Z]/g, '').slice(0, 4);

  if (rawRoom.length !== 4) {
    ws.close(1008, 'Invalid 4-letter room code');
    return;
  }

  let peers = rooms.get(rawRoom);
  if (!peers) {
    peers = new Set();
    rooms.set(rawRoom, peers);
  }

  if (peers.size >= 2) {
    ws.close(1008, 'Room full');
    return;
  }

  peers.add(ws);

  ws.on('message', (data, isBinary) => {
    for (const peer of peers) {
      if (peer !== ws && peer.readyState === 1) {
        peer.send(data, { binary: isBinary });
      }
    }
  });

  const cleanup = () => {
    peers.delete(ws);
    if (peers.size === 0) {
      rooms.delete(rawRoom);
    }
  };

  ws.on('close', cleanup);
  ws.on('error', cleanup);
});

server.listen(PORT, () => {
  console.log(`LoveLetter relay listening on port ${PORT}`);
});
