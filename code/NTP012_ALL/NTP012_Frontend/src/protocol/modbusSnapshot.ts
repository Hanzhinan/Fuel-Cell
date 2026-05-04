const RESPONSE_FUNCTION_CODE = 0x04;
const RESPONSE_BYTE_COUNT = 0x1e;
const RESPONSE_FRAME_LENGTH = 3 + RESPONSE_BYTE_COUNT + 2;
const READ_START_ADDRESS = 0x0000;
const READ_REGISTER_COUNT = 0x000f;

export interface ModbusReadRequestOptions {
  deviceAddress?: number;
  startAddress?: number;
  registerCount?: number;
}

export interface ModbusRealtimeSnapshot {
  deviceAddress: number;
  functionCode: number;
  systemStateCode: number;
  systemStateText: string;
  faultLevelCode: number;
  faultLevelText: string;
  systemPower: number;
  systemVoltage: number;
  systemCurrent: number;
  stackVoltage: number;
  stackCurrent: number;
  stackTemperature: number;
  hydrogenPressure: number;
  fanDuty: number;
  blowerDuty: number;
  intakeValveCode: number;
  intakeValveText: string;
  exhaustValveCode: number;
  exhaustValveText: string;
  faultCode11: number;
  faultCode12: number;
  rawFrameHex: string;
}

const systemStateMap: Record<number, string> = {
  0x0000: "SYSTEM_STANDBY",
  0x0001: "SYSTEM_STARTING",
  0x0002: "SYSTEM_RUNNING",
  0x0003: "SYSTEM_FAULT",
};

const faultLevelMap: Record<number, string> = {
  0x0000: "NORMAL",
  0x0001: "WARNING",
  0x0002: "FAULT",
};

const valveStateMap: Record<number, string> = {
  0x0000: "OFF",
  0x0001: "ON",
};

const getUint16 = (bytes: Uint8Array, offset: number): number =>
  ((bytes[offset] ?? 0) << 8) | (bytes[offset + 1] ?? 0);

export const bytesToHex = (value: Uint8Array): string =>
  Array.from(value)
    .map((item) => item.toString(16).toUpperCase().padStart(2, "0"))
    .join(" ");

export const hexStringToBytes = (value: string): Uint8Array => {
  const cleanHex = value.replace(/[^0-9a-fA-F]/g, "");
  if (!cleanHex.length) return new Uint8Array(0);
  if (cleanHex.length % 2 !== 0) {
    throw new Error("Hex string length must be even.");
  }

  const result = new Uint8Array(cleanHex.length / 2);
  for (let index = 0; index < result.length; index += 1) {
    result[index] = Number.parseInt(cleanHex.slice(index * 2, index * 2 + 2), 16);
  }
  return result;
};

export const calculateModbusCrc16 = (bytes: Uint8Array): number => {
  let crc = 0xffff;

  for (const value of bytes) {
    crc ^= value;
    for (let bit = 0; bit < 8; bit += 1) {
      if ((crc & 0x0001) !== 0) {
        crc = (crc >> 1) ^ 0xa001;
      } else {
        crc >>= 1;
      }
    }
  }

  return crc & 0xffff;
};

export const createModbusReadSnapshotRequest = (
  options: ModbusReadRequestOptions = {},
): Uint8Array => {
  const deviceAddress = options.deviceAddress ?? 0x01;
  const startAddress = options.startAddress ?? READ_START_ADDRESS;
  const registerCount = options.registerCount ?? READ_REGISTER_COUNT;

  const body = Uint8Array.from([
    deviceAddress & 0xff,
    RESPONSE_FUNCTION_CODE,
    (startAddress >> 8) & 0xff,
    startAddress & 0xff,
    (registerCount >> 8) & 0xff,
    registerCount & 0xff,
  ]);
  const crc = calculateModbusCrc16(body);

  return Uint8Array.from([...body, crc & 0xff, (crc >> 8) & 0xff]);
};

const keepPossibleFrameStart = (
  buffer: Uint8Array,
  deviceAddress: number,
): Uint8Array => {
  if (buffer.length === 0) return buffer;
  if (buffer[buffer.length - 1] === deviceAddress) {
    return buffer.slice(buffer.length - 1);
  }
  return new Uint8Array(0);
};

export const extractModbusSnapshotFrames = (
  buffer: Uint8Array,
  deviceAddress = 0x01,
): { frames: Uint8Array[]; rest: Uint8Array } => {
  const frames: Uint8Array[] = [];
  let offset = 0;

  while (offset < buffer.length) {
    let frameStart = -1;
    for (let index = offset; index < buffer.length - 1; index += 1) {
      if (
        buffer[index] === deviceAddress &&
        buffer[index + 1] === RESPONSE_FUNCTION_CODE
      ) {
        frameStart = index;
        break;
      }
    }

    if (frameStart === -1) {
      return {
        frames,
        rest: keepPossibleFrameStart(buffer.slice(offset), deviceAddress),
      };
    }

    if (buffer.length - frameStart < 3) {
      return { frames, rest: buffer.slice(frameStart) };
    }

    const byteCount = buffer[frameStart + 2] ?? 0;
    if (byteCount !== RESPONSE_BYTE_COUNT) {
      offset = frameStart + 1;
      continue;
    }

    const frameEnd = frameStart + RESPONSE_FRAME_LENGTH;
    if (buffer.length < frameEnd) {
      return { frames, rest: buffer.slice(frameStart) };
    }

    frames.push(buffer.slice(frameStart, frameEnd));
    offset = frameEnd;
  }

  return { frames, rest: new Uint8Array(0) };
};

export const parseModbusSnapshotFrame = (
  frame: Uint8Array,
): ModbusRealtimeSnapshot | null => {
  if (frame.length !== RESPONSE_FRAME_LENGTH) return null;
  if ((frame[1] ?? 0) !== RESPONSE_FUNCTION_CODE) return null;
  if ((frame[2] ?? 0) !== RESPONSE_BYTE_COUNT) return null;

  const body = frame.slice(0, frame.length - 2);
  const receivedCrc = getUint16(
    Uint8Array.from([frame[frame.length - 1] ?? 0, frame[frame.length - 2] ?? 0]),
    0,
  );
  const calculatedCrc = calculateModbusCrc16(body);
  if (receivedCrc !== calculatedCrc) return null;

  const systemStateCode = getUint16(frame, 3);
  const faultLevelCode = getUint16(frame, 5);
  const systemPower = getUint16(frame, 7);
  const systemVoltage = getUint16(frame, 9) / 10;
  const systemCurrent = getUint16(frame, 11) / 10;
  const stackVoltage = getUint16(frame, 13) / 10;
  const stackCurrent = getUint16(frame, 15) / 10;
  const stackTemperature = getUint16(frame, 17);
  const hydrogenPressure = getUint16(frame, 19);
  const fanDuty = getUint16(frame, 21);
  const blowerDuty = getUint16(frame, 23);
  const intakeValveCode = getUint16(frame, 25);
  const exhaustValveCode = getUint16(frame, 27);
  const faultCode11 = getUint16(frame, 29);
  const faultCode12 = getUint16(frame, 31);

  return {
    deviceAddress: frame[0] ?? 0,
    functionCode: frame[1] ?? 0,
    systemStateCode,
    systemStateText: systemStateMap[systemStateCode] ?? `UNKNOWN_${systemStateCode}`,
    faultLevelCode,
    faultLevelText: faultLevelMap[faultLevelCode] ?? `UNKNOWN_${faultLevelCode}`,
    systemPower,
    systemVoltage,
    systemCurrent,
    stackVoltage,
    stackCurrent,
    stackTemperature,
    hydrogenPressure,
    fanDuty,
    blowerDuty,
    intakeValveCode,
    intakeValveText: valveStateMap[intakeValveCode] ?? `UNKNOWN_${intakeValveCode}`,
    exhaustValveCode,
    exhaustValveText: valveStateMap[exhaustValveCode] ?? `UNKNOWN_${exhaustValveCode}`,
    faultCode11,
    faultCode12,
    rawFrameHex: bytesToHex(frame),
  };
};

export const parseFixtureHexFrames = (text: string): Uint8Array[] =>
  text
    .split(/\r?\n/)
    .map((line) => line.trim())
    .filter((line) => /^(?:[0-9A-Fa-f]{2}\s+)*[0-9A-Fa-f]{2}$/.test(line))
    .map((line) => hexStringToBytes(line));
