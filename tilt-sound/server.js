const express = require('express');
const { WebSocketServer } = require('ws');
const http = require('http');
const https = require('https');
const fs = require('fs');
const { spawn } = require('child_process');
const path = require('path');
const os = require('os');

const app = express();
const server = http.createServer(app);
const wss = new WebSocketServer({ server });

app.use(express.static(path.join(__dirname, 'public')));

function getLocalIP() {
  const interfaces = os.networkInterfaces();
  for (const name of Object.keys(interfaces)) {
    for (const iface of interfaces[name]) {
      if (iface.family === 'IPv4' && !iface.internal) {
        return iface.address;
      }
    }
  }
  return 'localhost';
}

const clients = new Map();
let clientId = 0;

function handleConnection(ws, req) {
  const id = ++clientId;
  const ua = req.headers['user-agent'] || '';
  const isMobile = /Mobi|Android|iPhone|iPad/i.test(ua);
  const deviceType = isMobile ? 'mobile' : 'desktop';

  clients.set(id, { ws, deviceType, id });

  ws.send(JSON.stringify({
    type: 'welcome',
    id,
    deviceType,
    localIP: getLocalIP(),
    port: HTTPS_PORT,
    sensorActive: !!sensorProcess,
    peers: Array.from(clients.values())
      .filter(c => c.id !== id)
      .map(c => ({ id: c.id, deviceType: c.deviceType }))
  }));

  broadcast({ type: 'peer-joined', id, deviceType }, id);

  ws.on('message', (data) => {
    try {
      const msg = JSON.parse(data);
      if (msg.type === 'tilt') {
        broadcast({ type: 'tilt', from: id, deviceType, x: msg.x, y: msg.y }, id);
      }
    } catch (e) {}
  });

  ws.on('close', () => {
    clients.delete(id);
    broadcast({ type: 'peer-left', id }, id);
  });
}

wss.on('connection', handleConnection);

function broadcast(data, excludeId) {
  const msg = JSON.stringify(data);
  clients.forEach((client, id) => {
    if (id !== excludeId && client.ws.readyState === 1) {
      client.ws.send(msg);
    }
  });
}

// ALS (Ambient Light Sensor) reader - lid angle proxy
let sensorProcess = null;
function startSensor() {
  const alsPath = path.join(__dirname, 'als-sensor');

  try {
    sensorProcess = spawn(alsPath);
    console.log('  ALS sensor connected');

    let buffer = '';
    sensorProcess.stdout.on('data', (data) => {
      buffer += data.toString();
      const lines = buffer.split('\n');
      buffer = lines.pop();
      for (const line of lines) {
        const parts = line.trim().split(',').map(Number);
        if (parts.length === 2 && parts.every(n => !isNaN(n))) {
          const [lux, baseLux] = parts;
          // Normalize: delta from baseline, mapped to ~-1..1
          // Typical indoor lux range: 100-2000
          const delta = lux - baseLux;
          const normalized = Math.max(-1, Math.min(1, delta / 500));
          broadcast({
            type: 'als',
            lux,
            baseLux,
            delta,
            y: normalized // lid angle maps to Y axis
          });
        }
      }
    });

    sensorProcess.stderr.on('data', (data) => {
      console.log('  ALS:', data.toString().trim());
    });

    sensorProcess.on('error', () => {
      sensorProcess = null;
      console.log('  ALS sensor not found - compile: gcc -o als-sensor als-sensor.c -framework IOKit -framework CoreFoundation');
    });

    sensorProcess.on('exit', (code) => {
      sensorProcess = null;
      if (code !== 0) console.log('  ALS sensor exited');
    });
  } catch (e) {
    console.log('  ALS sensor not available');
  }
}

const PORT = process.env.PORT || 3000;
const HTTPS_PORT = 3443;

// HTTPS for mobile DeviceOrientation (requires secure context)
let httpsServer = null;
try {
  const certPath = path.join(__dirname, 'cert.pem');
  const keyPath = path.join(__dirname, 'key.pem');
  if (fs.existsSync(certPath) && fs.existsSync(keyPath)) {
    const sslOptions = {
      key: fs.readFileSync(keyPath),
      cert: fs.readFileSync(certPath)
    };
    httpsServer = https.createServer(sslOptions, app);
    const wssSecure = new WebSocketServer({ server: httpsServer });
    wssSecure.on('connection', handleConnection);
    httpsServer.listen(HTTPS_PORT, '0.0.0.0');
  }
} catch (e) {}

server.listen(PORT, '0.0.0.0', () => {
  const ip = getLocalIP();
  console.log('');
  console.log('  =^._.^= Tilt Sound Server (Cat Edition)');
  console.log(`  Desktop:  http://localhost:${PORT}`);
  console.log(`  Mobile:   https://${ip}:${HTTPS_PORT}  (tilt sensor)`);
  console.log('');
  console.log('  Mobile: open URL -> accept cert warning -> START');
  console.log('  Tilt phone left/right = pitch, forward/back = speed');
  console.log('');
  startSensor();
});

process.on('SIGINT', () => {
  if (sensorProcess) sensorProcess.kill();
  process.exit();
});
