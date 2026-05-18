import {
  bytesToHex,
  createModbusReadHoldingRegistersRequest,
  createModbusReadSnapshotRequest,
  createModbusWriteMultipleRegistersRequest,
  extractModbusSnapshotFrames,
  getSnapshotPayloadVersion,
  getUiInjectionWriteAddress,
  MODBUS_V5_PAYLOAD_VERSION,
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
  ackTimeoutMs?: number;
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
type WriteAckWaiter = {
  startAddress: number;
  registerCount: number;
  resolve: (frame: Uint8Array) => void;
  reject: (error: Error) => void;
  timeoutId: ReturnType<typeof setTimeout>;
};

const snapshotListeners = new Set<SnapshotListener>();
let frameBuffer: Uint8Array<ArrayBufferLike> = new Uint8Array(0);
let deviceAddress = 0x01;
let latestSnapshot: ModbusRealtimeSnapshot | null = null;
let stopChunkSync: (() => void) | null = null;
let pollTimer: ReturnType<typeof setInterval> | null = null;
let pollTimeoutTimer: ReturnType<typeof setTimeout> | null = null;
let pollInFlight = false;
let activePollIntervalMs = 500;
let lastPollSentAt = 0;
const writeAckWaiters: WriteAckWaiter[] = [];
const pollIdleWaiters = new Set<() => void>();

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

const createModbusRequestError = (message: string): Error => new Error(message);

const getWriteAckStartAddress = (frame: Uint8Array): number =>
  ((frame[2] ?? 0) << 8) | (frame[3] ?? 0);

const getWriteAckRegisterCount = (frame: Uint8Array): number =>
  ((frame[4] ?? 0) << 8) | (frame[5] ?? 0);

const resolvePollIdle = (): void => {
  pollIdleWaiters.forEach((resolve) => resolve());
  pollIdleWaiters.clear();
};

const clearPollInFlight = (): void => {
  pollInFlight = false;
  if (pollTimeoutTimer) {
    clearTimeout(pollTimeoutTimer);
    pollTimeoutTimer = null;
  }
  resolvePollIdle();
};

const waitForPollIdle = async (timeoutMs = 1200): Promise<void> => {
  if (!pollInFlight) return;

  await new Promise<void>((resolve) => {
    const timeoutId = setTimeout(() => {
      pollIdleWaiters.delete(done);
      clearPollInFlight();
      resolve();
    }, timeoutMs);

    const done = (): void => {
      clearTimeout(timeoutId);
      resolve();
    };

    pollIdleWaiters.add(done);
  });
};

const waitForWriteAck = (
  startAddress: number,
  registerCount: number,
  timeoutMs: number,
): { promise: Promise<Uint8Array>; cancel: () => void } => {
  let waiter: WriteAckWaiter;

  const promise = new Promise<Uint8Array>((resolve, reject) => {
    const timeoutId = setTimeout(() => {
      const index = writeAckWaiters.indexOf(waiter);
      if (index >= 0) {
        writeAckWaiters.splice(index, 1);
      }
      reject(
        createModbusRequestError(
          `Modbus 0x10 写入超时：0x${startAddress.toString(16).toUpperCase().padStart(4, "0")}`,
        ),
      );
    }, timeoutMs);

    waiter = {
      startAddress,
      registerCount,
      resolve,
      reject,
      timeoutId,
    };
    writeAckWaiters.push(waiter);
  });

  const cancel = (): void => {
    const index = writeAckWaiters.indexOf(waiter);
    if (index >= 0) {
      writeAckWaiters.splice(index, 1);
    }
    clearTimeout(waiter.timeoutId);
  };

  return { promise, cancel };
};

const resolveWriteAck = (frame: Uint8Array): void => {
  const startAddress = getWriteAckStartAddress(frame);
  const registerCount = getWriteAckRegisterCount(frame);
  const waiterIndex = writeAckWaiters.findIndex(
    (item) =>
      item.startAddress === startAddress && item.registerCount === registerCount,
  );

  if (waiterIndex < 0) return;

  const [waiter] = writeAckWaiters.splice(waiterIndex, 1);
  if (!waiter) return;

  clearTimeout(waiter.timeoutId);
  waiter.resolve(frame);
};

const rejectPendingWrite = (error: Error): void => {
  const waiter = writeAckWaiters.shift();
  if (!waiter) return;

  clearTimeout(waiter.timeoutId);
  waiter.reject(error);
};

const ensureChunkSync = (): void => {
  if (stopChunkSync) return;

  stopChunkSync = webSerialTransport.subscribeChunks((chunk) => {
    frameBuffer = appendBytes(frameBuffer, chunk.bytes);

    const extracted = extractModbusSnapshotFrames(frameBuffer, deviceAddress);
    frameBuffer = extracted.rest;

    extracted.writeAckFrames.forEach((frame) => {
      console.info("[NTP012 modbus 0x10 ack]", bytesToHex(frame));
      resolveWriteAck(frame);
    });

    extracted.holdingFrames.forEach((frame) => {
      console.info("[NTP012 modbus 0x03 rx]", bytesToHex(frame));
    });

    extracted.exceptionFrames.forEach((frame) => {
      const exception = parseModbusExceptionFrame(frame);
      if (!exception) return;
      if (exception.functionCode === 0x84) {
        clearPollInFlight();
      }
      if (exception.functionCode === 0x90) {
        rejectPendingWrite(
          createModbusRequestError(
            `Modbus 0x10 异常：${exception.exceptionText} (${exception.rawFrameHex})`,
          ),
        );
      }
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
        payloadVersion !== MODBUS_V5_PAYLOAD_VERSION
      ) {
        console.warn(
          "[NTP012 payload version mismatch]",
          `expected=${MODBUS_V5_PAYLOAD_VERSION}`,
          `actual=${payloadVersion}`,
          bytesToHex(frame),
        );
        return;
      }
      const snapshot = parseModbusSnapshotFrame(frame);
      if (!snapshot) return;
      const receivedAt = Date.now();
      clearPollInFlight();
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
  if (pollInFlight) return;

  const request = createModbusReadSnapshotRequest({ deviceAddress });
  pollInFlight = true;
  lastPollSentAt = Date.now();
  pollTimeoutTimer = setTimeout(() => {
    console.warn("[NTP012 serial poll timeout]");
    clearPollInFlight();
  }, Math.max(900, activePollIntervalMs * 2));

  try {
    await webSerialTransport.sendBytes(request);
  } catch (error) {
    clearPollInFlight();
    throw error;
  }
};

const startPolling = (pollIntervalMs: number): void => {
  stopPolling();

  const intervalMs = Math.max(200, Math.round(pollIntervalMs || 500));
  activePollIntervalMs = intervalMs;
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

  startPolling(options.pollIntervalMs ?? 500);
  await pollSnapshotOnce();
};

export const disconnectBrowserSerial = async (): Promise<void> => {
  stopPolling();
  clearPollInFlight();
  writeAckWaiters.splice(0).forEach((waiter) => {
    clearTimeout(waiter.timeoutId);
    waiter.reject(createModbusRequestError("串口已断开，写入请求取消。"));
  });
  frameBuffer = new Uint8Array(0);
  await webSerialTransport.disconnect();
};

export const sendBrowserSerialText = async (text: string): Promise<void> => {
  await webSerialTransport.sendText(text);
};

export const sendBrowserSerialWriteRegisters = async (
  options: BrowserSerialWriteRegistersOptions,
): Promise<void> => {
  const targetDeviceAddress = options.deviceAddress ?? deviceAddress;
  const startAddress = options.startAddress;
  const registerCount = options.values.length;
  const request = createModbusWriteMultipleRegistersRequest({
    deviceAddress: targetDeviceAddress,
    startAddress,
    values: options.values,
  });
  const shouldResumePolling = pollTimer !== null;
  let ack: ReturnType<typeof waitForWriteAck> | null = null;

  stopPolling();

  try {
    await waitForPollIdle();
    ack = waitForWriteAck(
      startAddress,
      registerCount,
      options.ackTimeoutMs ?? Math.max(1200, activePollIntervalMs * 3),
    );
    await webSerialTransport.sendBytes(request);
    await ack.promise;
  } catch (error) {
    ack?.cancel();
    throw error;
  } finally {
    if (shouldResumePolling) {
      startPolling(activePollIntervalMs);
    }
  }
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
