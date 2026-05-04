import {
  createModbusReadSnapshotRequest,
  extractModbusSnapshotFrames,
  parseModbusSnapshotFrame,
  type ModbusRealtimeSnapshot as ParsedModbusRealtimeSnapshot,
} from "../protocol/modbusSnapshot";
import {
  type SerialChunk,
  type SerialConnectionState,
  webSerialTransport,
} from "../transport/webSerialTransport";

export interface BrowserSerialConnectOptions {
  baudRate: number;
  dataBits: number;
  stopBits: 1 | 2;
  pollIntervalMs?: number;
  deviceAddress?: number;
}

export interface ModbusRealtimeSnapshot extends ParsedModbusRealtimeSnapshot {
  receivedAt: number;
  responseTimeMs: number | null;
}

type SnapshotListener = (snapshot: ModbusRealtimeSnapshot) => void;

const snapshotListeners = new Set<SnapshotListener>();
let frameBuffer: Uint8Array<ArrayBufferLike> = new Uint8Array(0);
let deviceAddress = 0x01;
let latestSnapshot: ModbusRealtimeSnapshot | null = null;
let stopChunkSync: (() => void) | null = null;
let pollTimer: ReturnType<typeof setInterval> | null = null;
let lastPollSentAt = 0;

const appendBytes = (
  left: Uint8Array<ArrayBufferLike>,
  right: Uint8Array<ArrayBufferLike>,
): Uint8Array<ArrayBufferLike> => {
  const merged = new Uint8Array(left.length + right.length);
  merged.set(left, 0);
  merged.set(right, left.length);
  return merged;
};

const emitSnapshot = (snapshot: ModbusRealtimeSnapshot): void => {
  latestSnapshot = snapshot;
  snapshotListeners.forEach((listener) => listener(snapshot));
};

const ensureChunkSync = (): void => {
  if (stopChunkSync) return;

  stopChunkSync = webSerialTransport.subscribeChunks((chunk) => {
    frameBuffer = appendBytes(frameBuffer, chunk.bytes);

    const extracted = extractModbusSnapshotFrames(frameBuffer, deviceAddress);
    frameBuffer = extracted.rest;

    extracted.frames.forEach((frame) => {
      const snapshot = parseModbusSnapshotFrame(frame);
      if (!snapshot) return;
      const receivedAt = Date.now();
      emitSnapshot({
        ...snapshot,
        receivedAt,
        responseTimeMs:
          lastPollSentAt > 0 ? Math.max(0, receivedAt - lastPollSentAt) : null,
      });
    });
  });
};

const stopPolling = (): void => {
  if (!pollTimer) return;
  clearInterval(pollTimer);
  pollTimer = null;
};

const pollSnapshotOnce = async (): Promise<void> => {
  const request = createModbusReadSnapshotRequest({ deviceAddress });
  lastPollSentAt = Date.now();
  await webSerialTransport.sendBytes(request);
};

const startPolling = (pollIntervalMs: number): void => {
  stopPolling();

  const intervalMs = Math.max(200, Math.round(pollIntervalMs || 1000));
  pollTimer = setInterval(() => {
    void pollSnapshotOnce().catch((error) => {
      console.warn("[NTP012 serial poll error]", error);
    });
  }, intervalMs);
};

export const isBrowserSerialSupported = (): boolean => webSerialTransport.isSupported();

export const connectBrowserSerial = async (
  options: BrowserSerialConnectOptions,
): Promise<void> => {
  ensureChunkSync();
  frameBuffer = new Uint8Array(0);
  deviceAddress = options.deviceAddress ?? 0x01;

  await webSerialTransport.connect({
    baudRate: options.baudRate,
    dataBits: options.dataBits,
    stopBits: options.stopBits,
  });

  startPolling(options.pollIntervalMs ?? 1000);
  await pollSnapshotOnce();
};

export const disconnectBrowserSerial = async (): Promise<void> => {
  stopPolling();
  frameBuffer = new Uint8Array(0);
  await webSerialTransport.disconnect();
};

export const sendBrowserSerialText = async (text: string): Promise<void> => {
  await webSerialTransport.sendText(text);
};

export const subscribeSerialConnection = (
  listener: (state: SerialConnectionState, errorMessage: string) => void,
): (() => void) => webSerialTransport.subscribeState(listener);

export const subscribeSerialFrames = (
  listener: (chunk: SerialChunk) => void,
): (() => void) => webSerialTransport.subscribeChunks(listener);

export const subscribeRealtimeSnapshots = (
  listener: SnapshotListener,
): (() => void) => {
  snapshotListeners.add(listener);
  if (latestSnapshot) {
    listener(latestSnapshot);
  }
  return () => {
    snapshotListeners.delete(listener);
  };
};

export const getLatestRealtimeSnapshot = (): ModbusRealtimeSnapshot | null =>
  latestSnapshot;

export type { SerialChunk, SerialConnectionState };
