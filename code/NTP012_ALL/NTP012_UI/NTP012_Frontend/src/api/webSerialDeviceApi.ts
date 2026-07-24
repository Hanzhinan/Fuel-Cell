import {
  bytesToHex,
  calculateModbusCrc16,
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

export interface BrowserSerialReadHoldingRegistersOptions {
  deviceAddress?: number;
  startAddress: number;
  registerCount: number;
  responseTimeoutMs?: number;
}

export interface BrowserSerialUiInjectionRegisterWriteOptions {
  deviceAddress?: number;
  readAddress: number;
  value: number;
}

export interface BrowserSerialOtaProgress {
  stage: "enter" | "begin" | "data" | "end" | "query" | "copy" | "abort" | "done";
  percent: number;
  writtenBytes: number;
  totalBytes: number;
  statusText: string;
  response?: BrowserSerialOtaResponse;
}

export interface BrowserSerialOtaUpgradeOptions {
  file: File;
  deviceAddress?: number;
  appVersion?: number;
  chunkSize?: number;
  commandTimeoutMs?: number;
  bootloaderWaitMs?: number;
  abortSignal?: AbortSignal;
  onProgress?: (progress: BrowserSerialOtaProgress) => void;
}

export interface BrowserSerialOtaResponse {
  deviceAddress: number;
  functionCode: number;
  subCommand: number;
  status: number;
  state: number;
  error: number;
  writeOffset: number;
  appSize: number;
  rawFrameHex: string;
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
type HoldingReadWaiter = {
  registerCount: number;
  resolve: (values: number[]) => void;
  reject: (error: Error) => void;
  timeoutId: ReturnType<typeof setTimeout>;
};
type OtaResponseWaiter = {
  subCommand: number;
  resolve: (response: BrowserSerialOtaResponse) => void;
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
let otaEnterInFlight = false;
let currentSerialOptions: BrowserSerialConnectOptions | null = null;
let activePollIntervalMs = 200;
let lastPollSentAt = 0;
const writeAckWaiters: WriteAckWaiter[] = [];
const holdingReadWaiters: HoldingReadWaiter[] = [];
const otaResponseWaiters: OtaResponseWaiter[] = [];
const pollIdleWaiters = new Set<() => void>();
const OTA_FUNCTION_CODE = 0x41;
const OTA_EXCEPTION_FUNCTION_CODE = OTA_FUNCTION_CODE | 0x80;
const OTA_RESPONSE_LENGTH = 16;
const OTA_MAX_CHUNK_SIZE = 128;
const OTA_STATUS_OK = 0;
const DEFAULT_APP_BAUD_RATE = 115200;
const OTA_BOOTLOADER_ENTER_WAIT_MS = 600;
const OTA_BEGIN_TIMEOUT_MS = 15000;
const OTA_END_TIMEOUT_MS = 30000;
const OTA_APP_RESTORE_WAIT_MS = 8000;
const OTA_APP_RESTORE_TIMEOUT_MS = 15000;

const appendBytes = (
  left: Uint8Array<ArrayBufferLike>,
  right: Uint8Array<ArrayBufferLike>,
): Uint8Array<ArrayBufferLike> => {
  const merged = new Uint8Array(left.length + right.length);
  merged.set(left, 0);
  merged.set(right, left.length);
  return merged;
};

const appendCrc16 = (body: Uint8Array): Uint8Array => {
  const crc = calculateModbusCrc16(body);
  return Uint8Array.from([...body, crc & 0xff, (crc >> 8) & 0xff]);
};

const validateCrc16 = (frame: Uint8Array): boolean => {
  if (frame.length < 4) return false;
  const body = frame.slice(0, frame.length - 2);
  const receivedCrc =
    (((frame[frame.length - 1] ?? 0) << 8) | (frame[frame.length - 2] ?? 0)) >>> 0;
  return calculateModbusCrc16(body) === receivedCrc;
};

const getUint32Be = (bytes: Uint8Array, offset: number): number =>
  (
    ((bytes[offset] ?? 0) * 0x1000000) +
    (((bytes[offset + 1] ?? 0) << 16) | ((bytes[offset + 2] ?? 0) << 8) | (bytes[offset + 3] ?? 0))
  ) >>> 0;

const setUint32Be = (bytes: Uint8Array, offset: number, value: number): void => {
  const safeValue = value >>> 0;
  bytes[offset] = (safeValue >>> 24) & 0xff;
  bytes[offset + 1] = (safeValue >>> 16) & 0xff;
  bytes[offset + 2] = (safeValue >>> 8) & 0xff;
  bytes[offset + 3] = safeValue & 0xff;
};

const calculateCrc32 = (bytes: Uint8Array): number => {
  let crc = 0xffffffff;
  for (const value of bytes) {
    crc ^= value;
    for (let bit = 0; bit < 8; bit += 1) {
      crc = (crc & 1) !== 0 ? (crc >>> 1) ^ 0xedb88320 : crc >>> 1;
    }
  }
  return (crc ^ 0xffffffff) >>> 0;
};

const sleep = (durationMs: number): Promise<void> =>
  new Promise((resolve) => setTimeout(resolve, durationMs));

const getOtaPercent = (
  response: BrowserSerialOtaResponse | undefined,
  fallbackTotalBytes: number,
): number => {
  const totalBytes = response?.appSize || fallbackTotalBytes;
  if (totalBytes <= 0) return 0;
  const writtenBytes = response?.writeOffset ?? 0;
  return Math.max(0, Math.min(100, Math.round((writtenBytes / totalBytes) * 100)));
};

const createOtaRequest = (
  targetDeviceAddress: number,
  subCommand: number,
  payload: Uint8Array<ArrayBufferLike> = new Uint8Array(0),
): Uint8Array => {
  const body = new Uint8Array(3 + payload.length);
  body[0] = targetDeviceAddress & 0xff;
  body[1] = OTA_FUNCTION_CODE;
  body[2] = subCommand & 0xff;
  body.set(payload, 3);
  return appendCrc16(body);
};

const createOtaBeginPayload = (
  appSize: number,
  appCrc32: number,
  appVersion: number,
): Uint8Array => {
  const payload = new Uint8Array(12);
  setUint32Be(payload, 0, appSize);
  setUint32Be(payload, 4, appCrc32);
  setUint32Be(payload, 8, appVersion);
  return payload;
};

const createOtaDataPayload = (
  offset: number,
  chunk: Uint8Array<ArrayBufferLike>,
): Uint8Array => {
  const payload = new Uint8Array(5 + chunk.length);
  setUint32Be(payload, 0, offset);
  payload[4] = chunk.length & 0xff;
  payload.set(chunk, 5);
  return payload;
};

const parseOtaResponseFrame = (
  frame: Uint8Array,
): BrowserSerialOtaResponse | null => {
  if (frame.length !== OTA_RESPONSE_LENGTH || !validateCrc16(frame)) {
    return null;
  }
  if ((frame[1] ?? 0) !== OTA_FUNCTION_CODE) {
    return null;
  }
  return {
    deviceAddress: frame[0] ?? 0,
    functionCode: frame[1] ?? 0,
    subCommand: frame[2] ?? 0,
    status: frame[3] ?? 0,
    state: frame[4] ?? 0,
    error: frame[5] ?? 0,
    writeOffset: getUint32Be(frame, 6),
    appSize: getUint32Be(frame, 10),
    rawFrameHex: bytesToHex(frame),
  };
};

const extractOtaResponseFrames = (
  buffer: Uint8Array,
  targetDeviceAddress: number,
): {
  frames: BrowserSerialOtaResponse[];
  exceptionFrames: Uint8Array[];
  rest: Uint8Array;
} => {
  const frames: BrowserSerialOtaResponse[] = [];
  const exceptionFrames: Uint8Array[] = [];
  let offset = 0;

  while (offset < buffer.length) {
    let frameStart = -1;
    for (let index = offset; index < buffer.length; index += 1) {
      if (buffer[index] === targetDeviceAddress) {
        frameStart = index;
        break;
      }
    }

    if (frameStart === -1) {
      return { frames, exceptionFrames, rest: new Uint8Array(0) };
    }

    if (buffer.length - frameStart < 2) {
      return { frames, exceptionFrames, rest: buffer.slice(frameStart) };
    }

    const functionCode = buffer[frameStart + 1] ?? 0;
    let frameLength = 0;
    if (functionCode === OTA_FUNCTION_CODE) {
      frameLength = OTA_RESPONSE_LENGTH;
    } else if (functionCode === OTA_EXCEPTION_FUNCTION_CODE) {
      frameLength = 5;
    } else {
      return { frames, exceptionFrames, rest: buffer.slice(frameStart) };
    }

    if (buffer.length - frameStart < frameLength) {
      return { frames, exceptionFrames, rest: buffer.slice(frameStart) };
    }

    const frame = buffer.slice(frameStart, frameStart + frameLength);
    if (!validateCrc16(frame)) {
      offset = frameStart + 1;
      continue;
    }

    if (functionCode === OTA_FUNCTION_CODE) {
      const response = parseOtaResponseFrame(frame);
      if (response) {
        frames.push(response);
      }
    } else {
      exceptionFrames.push(frame);
    }

    offset = frameStart + frameLength;
  }

  return { frames, exceptionFrames, rest: new Uint8Array(0) };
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

const getHoldingRegisterValues = (frame: Uint8Array): number[] => {
  const byteCount = frame[2] ?? 0;
  const values: number[] = [];
  for (let offset = 0; offset + 1 < byteCount; offset += 2) {
    const high = frame[3 + offset] ?? 0;
    const low = frame[4 + offset] ?? 0;
    values.push((high << 8) | low);
  }
  return values;
};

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

const getAppSerialOptions = (
  targetDeviceAddress: number,
): BrowserSerialConnectOptions => currentSerialOptions ?? {
  baudRate: DEFAULT_APP_BAUD_RATE,
  dataBits: 8,
  stopBits: 1,
  pollIntervalMs: activePollIntervalMs,
  deviceAddress: targetDeviceAddress,
};

const waitForNextSnapshot = (timeoutMs: number): Promise<ModbusRealtimeSnapshot> => {
  let listener: SnapshotListener = () => undefined;
  return new Promise((resolve, reject) => {
    const timeoutId = setTimeout(() => {
      snapshotListeners.delete(listener);
      reject(createModbusRequestError("OTA 完成后等待设备重启并刷新实时数据超时。"));
    }, timeoutMs);

    listener = (snapshot) => {
      clearTimeout(timeoutId);
      snapshotListeners.delete(listener);
      resolve(snapshot);
    };
    snapshotListeners.add(listener);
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

const waitForHoldingRead = (
  registerCount: number,
  timeoutMs: number,
): { promise: Promise<number[]>; cancel: () => void } => {
  let waiter: HoldingReadWaiter;

  const promise = new Promise<number[]>((resolve, reject) => {
    const timeoutId = setTimeout(() => {
      const index = holdingReadWaiters.indexOf(waiter);
      if (index >= 0) {
        holdingReadWaiters.splice(index, 1);
      }
      reject(
        createModbusRequestError(
          `Modbus 0x03 读取超时：${registerCount} 个保持寄存器`,
        ),
      );
    }, timeoutMs);

    waiter = {
      registerCount,
      resolve,
      reject,
      timeoutId,
    };
    holdingReadWaiters.push(waiter);
  });

  const cancel = (): void => {
    const index = holdingReadWaiters.indexOf(waiter);
    if (index >= 0) {
      holdingReadWaiters.splice(index, 1);
    }
    clearTimeout(waiter.timeoutId);
  };

  return { promise, cancel };
};

const waitForOtaResponse = (
  subCommand: number,
  timeoutMs: number,
): { promise: Promise<BrowserSerialOtaResponse>; cancel: () => void } => {
  let waiter: OtaResponseWaiter;

  const promise = new Promise<BrowserSerialOtaResponse>((resolve, reject) => {
    const timeoutId = setTimeout(() => {
      const index = otaResponseWaiters.indexOf(waiter);
      if (index >= 0) {
        otaResponseWaiters.splice(index, 1);
      }
      reject(
        createModbusRequestError(
          `Bootloader OTA 0x41 子命令 0x${subCommand.toString(16).toUpperCase().padStart(2, "0")} 超时。`,
        ),
      );
    }, timeoutMs);

    waiter = {
      subCommand,
      resolve,
      reject,
      timeoutId,
    };
    otaResponseWaiters.push(waiter);
  });

  const cancel = (): void => {
    const index = otaResponseWaiters.indexOf(waiter);
    if (index >= 0) {
      otaResponseWaiters.splice(index, 1);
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

const resolveHoldingRead = (frame: Uint8Array): void => {
  const values = getHoldingRegisterValues(frame);
  const waiterIndex = holdingReadWaiters.findIndex(
    (item) => item.registerCount === values.length,
  );
  const [waiter] = holdingReadWaiters.splice(
    waiterIndex >= 0 ? waiterIndex : 0,
    1,
  );
  if (!waiter) return;

  clearTimeout(waiter.timeoutId);
  waiter.resolve(values);
};

const rejectPendingHoldingRead = (error: Error): void => {
  const waiter = holdingReadWaiters.shift();
  if (!waiter) return;

  clearTimeout(waiter.timeoutId);
  waiter.reject(error);
};

const resolveOtaResponse = (response: BrowserSerialOtaResponse): void => {
  const waiterIndex = otaResponseWaiters.findIndex(
    (item) => item.subCommand === response.subCommand,
  );
  if (waiterIndex < 0) return;

  const [waiter] = otaResponseWaiters.splice(waiterIndex, 1);
  if (!waiter) return;

  clearTimeout(waiter.timeoutId);
  waiter.resolve(response);
};

const rejectPendingOtaResponse = (error: Error): void => {
  const waiter = otaResponseWaiters.shift();
  if (!waiter) return;

  clearTimeout(waiter.timeoutId);
  waiter.reject(error);
};

const ensureChunkSync = (): void => {
  if (stopChunkSync) return;

  stopChunkSync = webSerialTransport.subscribeChunks((chunk) => {
    frameBuffer = appendBytes(frameBuffer, chunk.bytes);

    const firstOtaExtracted = extractOtaResponseFrames(frameBuffer, deviceAddress);
    frameBuffer = firstOtaExtracted.rest;

    firstOtaExtracted.frames.forEach((response) => {
      console.info("[NTP012 bootloader ota rx]", response.rawFrameHex);
      resolveOtaResponse(response);
    });

    firstOtaExtracted.exceptionFrames.forEach((frame) => {
      const exception = parseModbusExceptionFrame(frame);
      rejectPendingOtaResponse(
        createModbusRequestError(
          exception
            ? `Bootloader OTA 异常：${exception.exceptionText} (${exception.rawFrameHex})`
            : `Bootloader OTA 异常：${bytesToHex(frame)}`,
        ),
      );
    });

    const extracted = extractModbusSnapshotFrames(frameBuffer, deviceAddress);
    frameBuffer = extracted.rest;

    const trailingOtaExtracted = extractOtaResponseFrames(frameBuffer, deviceAddress);
    frameBuffer = trailingOtaExtracted.rest;

    trailingOtaExtracted.frames.forEach((response) => {
      console.info("[NTP012 bootloader ota rx]", response.rawFrameHex);
      resolveOtaResponse(response);
    });

    trailingOtaExtracted.exceptionFrames.forEach((frame) => {
      const exception = parseModbusExceptionFrame(frame);
      rejectPendingOtaResponse(
        createModbusRequestError(
          exception
            ? `Bootloader OTA 异常：${exception.exceptionText} (${exception.rawFrameHex})`
            : `Bootloader OTA 异常：${bytesToHex(frame)}`,
        ),
      );
    });

    extracted.writeAckFrames.forEach((frame) => {
      console.info("[NTP012 modbus 0x10 ack]", bytesToHex(frame));
      resolveWriteAck(frame);
    });

    extracted.holdingFrames.forEach((frame) => {
      console.info("[NTP012 modbus 0x03 rx]", bytesToHex(frame));
      resolveHoldingRead(frame);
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
      if (exception.functionCode === 0x83) {
        rejectPendingHoldingRead(
          createModbusRequestError(
            `Modbus 0x03 异常：${exception.exceptionText} (${exception.rawFrameHex})`,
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
  if (pollInFlight || otaEnterInFlight) return;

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

  const intervalMs = Math.max(200, Math.round(pollIntervalMs || 200));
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
  const nextSerialOptions: BrowserSerialConnectOptions = {
    ...options,
    deviceAddress,
  };

  await webSerialTransport.connect({
    baudRate: options.baudRate,
    dataBits: options.dataBits,
    parity: "none",
    stopBits: options.stopBits,
  });
  currentSerialOptions = nextSerialOptions;

  startPolling(options.pollIntervalMs ?? 200);
  await pollSnapshotOnce();
};

export const disconnectBrowserSerial = async (): Promise<void> => {
  stopPolling();
  clearPollInFlight();
  writeAckWaiters.splice(0).forEach((waiter) => {
    clearTimeout(waiter.timeoutId);
    waiter.reject(createModbusRequestError("串口已断开，写入请求取消。"));
  });
  holdingReadWaiters.splice(0).forEach((waiter) => {
    clearTimeout(waiter.timeoutId);
    waiter.reject(createModbusRequestError("串口已断开，读取请求取消。"));
  });
  otaResponseWaiters.splice(0).forEach((waiter) => {
    clearTimeout(waiter.timeoutId);
    waiter.reject(createModbusRequestError("串口已断开，OTA 请求取消。"));
  });
  frameBuffer = new Uint8Array(0);
  await webSerialTransport.disconnect();
  currentSerialOptions = null;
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
  options: BrowserSerialReadHoldingRegistersOptions,
): Promise<number[]> => {
  const request = createModbusReadHoldingRegistersRequest({
    deviceAddress: options.deviceAddress ?? deviceAddress,
    startAddress: options.startAddress,
    registerCount: options.registerCount,
  });
  const shouldResumePolling = pollTimer !== null;
  let read: ReturnType<typeof waitForHoldingRead> | null = null;

  stopPolling();

  try {
    await waitForPollIdle();
    read = waitForHoldingRead(
      options.registerCount,
      options.responseTimeoutMs ?? Math.max(1200, activePollIntervalMs * 3),
    );
    await webSerialTransport.sendBytes(request);
    return await read.promise;
  } catch (error) {
    read?.cancel();
    throw error;
  } finally {
    if (shouldResumePolling) {
      startPolling(activePollIntervalMs);
    }
  }
};

const assertOtaStatusOk = (
  response: BrowserSerialOtaResponse,
  label: string,
): void => {
  if (response.status === OTA_STATUS_OK) return;
  throw createModbusRequestError(
    `${label}失败：status=${response.status} state=${response.state} error=${response.error} offset=${response.writeOffset}/${response.appSize}`,
  );
};

const sendOtaCommand = async (
  targetDeviceAddress: number,
  subCommand: number,
  payload: Uint8Array<ArrayBufferLike>,
  timeoutMs: number,
): Promise<BrowserSerialOtaResponse> => {
  const request = createOtaRequest(targetDeviceAddress, subCommand, payload);
  const waiter = waitForOtaResponse(subCommand, timeoutMs);
  try {
    await webSerialTransport.sendBytes(request);
    return await waiter.promise;
  } catch (error) {
    waiter.cancel();
    throw error;
  }
};

export const sendBrowserSerialAbortOta = async (
  targetDeviceAddress: number = deviceAddress,
  commandTimeoutMs = 3500,
): Promise<BrowserSerialOtaResponse> => {
  const shouldResumePolling = pollTimer !== null;
  stopPolling();

  try {
    await waitForPollIdle();
    const response = await sendOtaCommand(
      targetDeviceAddress,
      0x05,
      new Uint8Array(0),
      commandTimeoutMs,
    );
    assertOtaStatusOk(response, "取消升级");
    return response;
  } finally {
    if (shouldResumePolling) {
      startPolling(activePollIntervalMs);
    }
  }
};

export const sendBrowserSerialOtaUpgrade = async (
  options: BrowserSerialOtaUpgradeOptions,
): Promise<BrowserSerialOtaResponse> => {
  const targetDeviceAddress = options.deviceAddress ?? deviceAddress;
  const fileName = options.file.name.toLowerCase();
  if (!fileName.endsWith(".bin")) {
    throw createModbusRequestError("Bootloader v1 仅支持 .bin 固件文件。");
  }

  const fileBytes = new Uint8Array(await options.file.arrayBuffer());
  if (fileBytes.length === 0) {
    throw createModbusRequestError("固件文件为空，无法升级。");
  }

  const chunkSize = Math.min(
    OTA_MAX_CHUNK_SIZE,
    Math.max(1, Math.round(options.chunkSize ?? OTA_MAX_CHUNK_SIZE)),
  );
  const commandTimeoutMs = options.commandTimeoutMs ?? 3500;
  const bootloaderWaitMs = options.bootloaderWaitMs ?? OTA_BOOTLOADER_ENTER_WAIT_MS;
  const appSize = fileBytes.length;
  const appCrc32 = calculateCrc32(fileBytes);
  const appVersion = options.appVersion ?? 0;
  const shouldResumePolling = pollTimer !== null;
  const appSerialOptions = getAppSerialOptions(targetDeviceAddress);
  let canAbortBootloader = false;
  let pollingRestored = false;
  let latestOtaResponse: BrowserSerialOtaResponse | undefined;

  const report = (
    stage: BrowserSerialOtaProgress["stage"],
    percent: number,
    statusText: string,
    response?: BrowserSerialOtaResponse,
  ): void => {
    options.onProgress?.({
      stage,
      percent,
      writtenBytes: response?.writeOffset ?? (stage === "done" ? appSize : 0),
      totalBytes: appSize,
      statusText,
      response,
    });
  };

  const abortAndThrow = async (): Promise<never> => {
    if (canAbortBootloader) {
      report("abort", getOtaPercent(latestOtaResponse, appSize), "发送取消升级命令");
      const abortResponse = await sendOtaCommand(
        targetDeviceAddress,
        0x05,
        new Uint8Array(0),
        commandTimeoutMs,
      );
      latestOtaResponse = abortResponse;
      report("abort", getOtaPercent(abortResponse, appSize), "OTA 已取消", abortResponse);
    }
    throw createModbusRequestError("OTA 已取消。");
  };

  const ensureNotAborted = async (): Promise<void> => {
    if (options.abortSignal?.aborted) {
      await abortAndThrow();
    }
  };

  try {
    await waitForPollIdle();
    await ensureNotAborted();
    report("enter", 1, "发送进入 Bootloader 命令");
    otaEnterInFlight = true;
    const enterResponse = await sendOtaCommand(
      targetDeviceAddress,
      0x00,
      new Uint8Array(0),
      commandTimeoutMs,
    );
    assertOtaStatusOk(enterResponse, "进入 Bootloader");
    latestOtaResponse = enterResponse;
    stopPolling();
    otaEnterInFlight = false;

    report(
      "enter",
      3,
      `等待 Bootloader 接管串口（${appSerialOptions.baudRate}）`,
      enterResponse,
    );
    frameBuffer = new Uint8Array(0);
    await sleep(bootloaderWaitMs);

    await ensureNotAborted();
    report("query", 4, `确认 Bootloader 在线（${appSerialOptions.baudRate}）`, enterResponse);
    let bootloaderQueryResponse: BrowserSerialOtaResponse;
    try {
      bootloaderQueryResponse = await sendOtaCommand(
        targetDeviceAddress,
        0x04,
        new Uint8Array(0),
        commandTimeoutMs,
      );
    } catch (error) {
      throw createModbusRequestError(
        `未进入 Bootloader / Bootloader 485 未响应：${error instanceof Error ? error.message : "QUERY 超时"}`,
      );
    }
    assertOtaStatusOk(bootloaderQueryResponse, "确认 Bootloader 在线");
    latestOtaResponse = bootloaderQueryResponse;
    canAbortBootloader = true;

    await ensureNotAborted();
    report("begin", 5, "发送升级开始命令，等待擦除备份区");
    const beginResponse = await sendOtaCommand(
      targetDeviceAddress,
      0x01,
      createOtaBeginPayload(appSize, appCrc32, appVersion),
      Math.max(commandTimeoutMs, OTA_BEGIN_TIMEOUT_MS),
    );
    assertOtaStatusOk(beginResponse, "开始升级");
    latestOtaResponse = beginResponse;

    for (let offset = 0; offset < fileBytes.length; offset += chunkSize) {
      await ensureNotAborted();
      const chunk = fileBytes.slice(offset, Math.min(offset + chunkSize, fileBytes.length));
      const dataResponse = await sendOtaCommand(
        targetDeviceAddress,
        0x02,
        createOtaDataPayload(offset, chunk),
        commandTimeoutMs,
      );
      assertOtaStatusOk(dataResponse, "写入固件数据");
      latestOtaResponse = dataResponse;
      const percent = getOtaPercent(dataResponse, appSize);
      report(
        "data",
        percent,
        `写入固件 ${dataResponse.writeOffset}/${appSize} 字节`,
        dataResponse,
      );
    }

    await ensureNotAborted();
    report("end", 96, "发送结束校验命令");
    const endResponse = await sendOtaCommand(
      targetDeviceAddress,
      0x03,
      new Uint8Array(0),
      Math.max(commandTimeoutMs, OTA_END_TIMEOUT_MS),
    );
    assertOtaStatusOk(endResponse, "结束校验");
    latestOtaResponse = endResponse;
    canAbortBootloader = false;

    report(
      "copy",
      Math.max(getOtaPercent(endResponse, appSize), 100),
      "固件校验完成，等待设备自动重启",
      endResponse,
    );

    await sleep(OTA_APP_RESTORE_WAIT_MS);
    await ensureNotAborted();

    report("query", 100, "等待设备重启后刷新实时数据", endResponse);
    frameBuffer = new Uint8Array(0);

    const snapshotPromise = waitForNextSnapshot(OTA_APP_RESTORE_TIMEOUT_MS);
    if (shouldResumePolling) {
      startPolling(activePollIntervalMs);
      pollingRestored = true;
    }
    await pollSnapshotOnce();
    await snapshotPromise;

    report(
      "done",
      100,
      "OTA 完成，设备已重启并恢复实时数据",
      endResponse,
    );
    return endResponse;
  } catch (error) {
    if (
      error instanceof Error &&
      error.message.includes("Serial writer is not available")
    ) {
      throw createModbusRequestError(
        "设备复位后串口断开。请重新连接串口后再继续 OTA，或改用本地网关托管升级。",
      );
    }
    throw error;
  } finally {
    otaEnterInFlight = false;
    if (shouldResumePolling && !pollingRestored) {
      frameBuffer = new Uint8Array(0);
      startPolling(activePollIntervalMs);
    }
  }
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
