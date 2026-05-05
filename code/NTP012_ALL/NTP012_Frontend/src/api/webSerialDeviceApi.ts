import {
  bytesToHex,
  createModbusReadHoldingRegistersRequest,
  createModbusReadSnapshotRequest,
  createModbusWriteMultipleRegistersRequest,
  extractModbusSnapshotFrames,
  getSnapshotPayloadVersion,
  getUiInjectionWriteAddress,
  MODBUS_V4_PAYLOAD_VERSION,
  parseModbusExceptionFrame,
  parseModbusSnapshotFrame,
  UI_INJECTION_ENABLE_REGISTER,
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

export interface BrowserSerialWriteRegistersOptions {
  deviceAddress?: number;
  startAddress: number;
  values: number[];
}

export interface BrowserSerialUiInjectionRegisterWriteOptions {
  deviceAddress?: number;
  readAddress: number;
  value: number;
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

    extracted.writeAckFrames.forEach((frame) => {
      console.info("[NTP012 modbus 0x10 ack]", bytesToHex(frame));
    });

    extracted.holdingFrames.forEach((frame) => {
      console.info("[NTP012 modbus 0x03 rx]", bytesToHex(frame));
    });

    extracted.exceptionFrames.forEach((frame) => {
      const exception = parseModbusExceptionFrame(frame);
      if (!exception) return;
      console.warn(
        "[NTP012 modbus exception]",
        `func=0x${exception.functionCode.toString(16).toUpperCase()}`,
        `code=0x${exception.exceptionCode.toString(16).toUpperCase().padStart(2, "0")}`,
        exception.exceptionText,
        exception.rawFrameHex,
      );
    });

    extracted.frames.forEach((frame) => {
      const payloadVersion = getSnapshotPayloadVersion(frame);
      if (
        payloadVersion != null &&
        payloadVersion !== MODBUS_V4_PAYLOAD_VERSION
      ) {
        console.warn(
          "[NTP012 payload version mismatch]",
          `expected=${MODBUS_V4_PAYLOAD_VERSION}`,
          `actual=${payloadVersion}`,
          bytesToHex(frame),
        );
        return;
      }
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

export const sendBrowserSerialWriteRegisters = async (
  options: BrowserSerialWriteRegistersOptions,
): Promise<void> => {
  const request = createModbusWriteMultipleRegistersRequest({
    deviceAddress: options.deviceAddress ?? deviceAddress,
    startAddress: options.startAddress,
    values: options.values,
  });
  await webSerialTransport.sendBytes(request);
};

export const sendBrowserSerialReadHoldingRegisters = async (
  options: { deviceAddress?: number; startAddress: number; registerCount: number },
): Promise<void> => {
  const request = createModbusReadHoldingRegistersRequest({
    deviceAddress: options.deviceAddress ?? deviceAddress,
    startAddress: options.startAddress,
    registerCount: options.registerCount,
  });
  await webSerialTransport.sendBytes(request);
};

export const sendBrowserSerialSetUiInjectionEnabled = async (
  enabled: boolean,
  targetDeviceAddress?: number,
): Promise<void> => {
  await sendBrowserSerialWriteRegisters({
    deviceAddress: targetDeviceAddress ?? deviceAddress,
    startAddress: UI_INJECTION_ENABLE_REGISTER,
    values: [enabled ? 1 : 0],
  });
};

export const sendBrowserSerialWriteUiInjectionRegister = async (
  options: BrowserSerialUiInjectionRegisterWriteOptions,
): Promise<void> => {
  await sendBrowserSerialWriteRegisters({
    deviceAddress: options.deviceAddress ?? deviceAddress,
    startAddress: getUiInjectionWriteAddress(options.readAddress),
    values: [options.value],
  });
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
