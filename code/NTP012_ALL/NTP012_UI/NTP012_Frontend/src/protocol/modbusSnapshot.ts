const READ_INPUT_REGISTERS_FUNCTION_CODE = 0x04;
const READ_HOLDING_REGISTERS_FUNCTION_CODE = 0x03;
const WRITE_MULTIPLE_REGISTERS_FUNCTION_CODE = 0x10;
const MODBUS_EXCEPTION_FUNCTION_MASK = 0x80;
export const MODBUS_V5_PAYLOAD_VERSION = 0x0005;
export const UI_INJECTION_ENABLE_REGISTER = 0x0100;
export const UI_INJECTION_WRITE_START_ADDRESS = 0x0101;
export const UI_INJECTION_WRITE_END_ADDRESS = 0x012f;

const READ_START_ADDRESS = 0x0000;
const READ_REGISTER_COUNT = 0x0030;
const SNAPSHOT_RESPONSE_BYTE_COUNT = READ_REGISTER_COUNT * 2;
const SNAPSHOT_RESPONSE_FRAME_LENGTH = 3 + SNAPSHOT_RESPONSE_BYTE_COUNT + 2;

const START_BLOCK_REASON_NONE = 0;

export interface ModbusReadRequestOptions {
  deviceAddress?: number;
  startAddress?: number;
  registerCount?: number;
}

export interface ModbusWriteRegistersRequestOptions {
  deviceAddress?: number;
  startAddress: number;
  values: number[];
}

export interface ModbusExceptionFrame {
  deviceAddress: number;
  functionCode: number;
  exceptionCode: number;
  exceptionText: string;
  rawFrameHex: string;
}

export interface ModbusRealtimeSnapshot {
  deviceAddress: number;
  functionCode: number;
  payloadVersion: number;
  payloadSupported: boolean;
  currentSystemStatusCode: number;
  lastSystemStatusCode: number;
  systemStateCode: number;
  systemStateText: string;
  lastSystemStateText: string;
  faultLevelCode: number;
  faultLevelText: string;
  faultSeverityCode: number;
  faultSeverityText: string;
  systemPower: number;
  systemVoltage: number;
  systemCurrent: number;
  stackVoltage: number;
  stackCurrent: number;
  stackTemperature: number;
  hydrogenPressure: number;
  fanDuty: number;
  intakeValveCode: number;
  intakeValveText: string;
  exhaustValveCode: number;
  exhaustValveText: string;
  valveStatusBits: number;
  currentFaultCode: number;
  lastFaultCode: number;
  dcdcFaultCode: number;
  activeFaultBitsLow: number;
  activeFaultBitsHigh: number;
  activeFaultBits: number;
  activeFaultTexts: string[];
  purgeOpenCountLow: number;
  purgeOpenCountHigh: number;
  purgeOpenCount: number;
  purgeOpenTimeMsLow: number;
  purgeOpenTimeMsHigh: number;
  purgeOpenTimeMs: number;
  purgeOpenTimeS: number;
  protectSourceCode: number;
  protectSourceText: string;
  protectionTriggerCount: number;
  sensorSelfCheckBits: number;
  stackTempSensorOk: boolean;
  inH2PressureSensorOk: boolean;
  envTempSensorOk: boolean;
  bottleH2PressureSensorOk: boolean;
  startConditionBits: number;
  startBlockReasonCode: number;
  startBlockReasonText: string;
  resetReasonCode: number;
  resetReasonText: string;
  stateMachineState: number;
  stateMachineLast: number;
  dcdcEnableCode: number;
  dcdcEnableText: string;
  dcdcTargetVoltage: number;
  dcdcTargetCurrent: number;
  eventTickHigh: number;
  eventTickLow: number;
  eventTick: number;
  snapshotStackVoltage: number;
  snapshotStackCurrent: number;
  snapshotDcVoltage: number;
  snapshotDcCurrent: number;
  snapshotStackTemperature: number;
  snapshotDcTemperature: number;
  snapshotEnvTemperature: number;
  snapshotInH2Pressure: number;
  snapshotBottleH2Pressure: number;
  deviceIdHigh: number;
  deviceIdLow: number;
  deviceIdHex: string;
  hardwareVersionCode: number;
  hardwareVersionText: string;
  softwareVersionHigh: number;
  softwareVersionLow: number;
  softwareVersionText: string;
  rawFrameHex: string;
}

const systemStateMap: Record<number, string> = {
  0x0000: "SYSTEM_STANDBY",
  0x0001: "SYSTEM_SELF_TESTING",
  0x0002: "SYSTEM_STARTING",
  0x0003: "SYSTEM_RUNNING",
  0x0004: "SYSTEM_SHUTTING_DOWN",
  0x0005: "SYSTEM_SHUTDOWN",
  0x000b: "SYSTEM_PROTECT_SHUTDOWN",
  0x000c: "SYSTEM_CRITICAL_SHUTDOWN",
  0x000f: "SYSTEM_ALARM",
  0x0011: "SYSTEM_STARTUP_FAILURE",
  0x0064: "SYSTEM_TEST",
};

const faultLevelMap: Record<number, string> = {
  0x0000: "NORMAL",
  0x0001: "WARNING",
  0x0002: "FAULT",
};

const protectSourceMap: Record<number, string> = {
  0x0000: "无",
  0x0001: "电堆过压",
  0x0002: "电堆欠压",
  0x0003: "电堆过流",
  0x0004: "电堆过温",
  0x0005: "电堆低温",
  0x0006: "进氢过压",
  0x0007: "进氢欠压",
  0x0008: "瓶氢欠压",
  0x0009: "氢泄漏",
  0x000a: "DCDC过温",
  0x000b: "环境过温",
  0x000c: "环境低温",
  0x000d: "DCDC故障",
  0x0014: "电堆温传自检",
  0x0015: "进氢压传自检",
  0x0016: "瓶氢压传自检",
  0x0017: "环境温传自检",
};

const startBlockReasonMap: Record<number, string> = {
  0x0000: "无阻塞",
  0x0001: "电堆电压低",
  0x0002: "进氢压力低",
  0x0003: "电堆温传故障",
  0x0004: "进氢压传故障",
  0x0005: "阀状态未就绪",
  0x0006: "吹扫未完成",
  0x0007: "DCDC不允许启动",
  0x0008: "环境温传故障",
  0x0009: "瓶氢压传故障",
  0x000a: "启动失败锁存",
};

const resetReasonMap: Record<number, string> = {
  0x0000: "无",
  0x0001: "复位命令",
  0x0002: "急停",
  0x0003: "保护停机",
  0x0004: "启动失败",
};

const modbusExceptionMap: Record<number, string> = {
  0x01: "非法功能码",
  0x02: "非法数据地址",
  0x03: "非法数据值",
  0x04: "从站执行失败",
};

const activeFaultBitTextMap: Record<number, string> = {
  0: "电堆过压",
  1: "电堆欠压",
  2: "电堆过流",
  3: "电堆过温",
  4: "电堆低温",
  5: "电堆温度传感器故障",
  6: "进氢过压",
  7: "进氢欠压",
  8: "进氢压力传感器故障",
  9: "DCDC输出过压",
  10: "DCDC过流",
  11: "DCDC反流",
  12: "DCDC过温",
  13: "DCDC输入欠压",
  14: "DCDC超时",
  15: "DCDC未知故障",
};

const getUint16 = (bytes: Uint8Array, offset: number): number =>
  ((bytes[offset] ?? 0) << 8) | (bytes[offset + 1] ?? 0);

const getInt16 = (bytes: Uint8Array, offset: number): number => {
  const value = getUint16(bytes, offset);
  return value >= 0x8000 ? value - 0x10000 : value;
};

const getRegisterUint16 = (frame: Uint8Array, registerIndex: number): number =>
  getUint16(frame, 3 + registerIndex * 2);

const getRegisterInt16 = (frame: Uint8Array, registerIndex: number): number =>
  getInt16(frame, 3 + registerIndex * 2);

const getSystemStateText = (value: number): string =>
  systemStateMap[value] ?? `SYSTEM_UNKNOWN_${value}`;

const getFaultLevelText = (value: number): string =>
  faultLevelMap[value] ?? `UNKNOWN_${value}`;

const getProtectSourceText = (value: number): string =>
  protectSourceMap[value] ?? `未知保护源(${value})`;

const getStartBlockReasonText = (value: number): string =>
  startBlockReasonMap[value] ?? `未知阻塞(${value})`;

const getResetReasonText = (value: number): string =>
  resetReasonMap[value] ?? `未知复位(${value})`;

const getExceptionText = (value: number): string =>
  modbusExceptionMap[value] ?? `未知异常(${value})`;

const hasBitFlag = (value: number, bit: number): boolean =>
  ((value >> bit) & 0x0001) === 0x0001;

export const getUiInjectionWriteAddress = (readRegisterAddress: number): number => {
  if (readRegisterAddress < 0x0001 || readRegisterAddress > 0x002f) {
    throw new Error(`UI注入写地址超出范围: 0x${readRegisterAddress.toString(16).toUpperCase()}`);
  }
  return UI_INJECTION_ENABLE_REGISTER + readRegisterAddress;
};

const getActiveFaultTexts = (
  activeFaultBitsLow: number,
  activeFaultBitsHigh: number,
): string[] => {
  const texts: string[] = [];
  for (let bit = 0; bit < 16; bit += 1) {
    if (hasBitFlag(activeFaultBitsLow, bit)) {
      texts.push(activeFaultBitTextMap[bit] ?? `fault_bit_${bit}`);
    }
  }
  for (let bit = 0; bit < 16; bit += 1) {
    if (hasBitFlag(activeFaultBitsHigh, bit)) {
      texts.push(`reserved_fault_bit_${bit + 16}`);
    }
  }
  return texts;
};

const toVersionText = (value: number): string => {
  const major = (value >> 8) & 0xff;
  const minor = value & 0xff;
  return `V${major}.${minor}`;
};

const toSoftwareDigits = (value: number): string =>
  value.toString(10).padStart(4, "0");

const keepPossibleFrameStart = (
  buffer: Uint8Array,
  deviceAddress: number,
): Uint8Array => {
  if (buffer.length === 0) {
    return buffer;
  }

  for (let index = Math.max(0, buffer.length - 5); index < buffer.length; index += 1) {
    if (buffer[index] === deviceAddress) {
      return buffer.slice(index);
    }
  }

  return new Uint8Array(0);
};

const appendCrc = (body: Uint8Array): Uint8Array => {
  const crc = calculateModbusCrc16(body);
  return Uint8Array.from([...body, crc & 0xff, (crc >> 8) & 0xff]);
};

const validateFrameCrc = (frame: Uint8Array): boolean => {
  if (frame.length < 4) {
    return false;
  }

  const body = frame.slice(0, frame.length - 2);
  const receivedCrc =
    (((frame[frame.length - 1] ?? 0) << 8) | (frame[frame.length - 2] ?? 0)) >>> 0;
  return calculateModbusCrc16(body) === receivedCrc;
};

export const bytesToHex = (value: Uint8Array): string =>
  Array.from(value)
    .map((item) => item.toString(16).toUpperCase().padStart(2, "0"))
    .join(" ");

export const hexStringToBytes = (value: string): Uint8Array => {
  const cleanHex = value.replace(/[^0-9a-fA-F]/g, "");
  if (!cleanHex.length) {
    return new Uint8Array(0);
  }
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
): Uint8Array =>
  createModbusReadInputRegistersRequest({
    deviceAddress: options.deviceAddress,
    startAddress: options.startAddress,
    registerCount: options.registerCount,
  });

export const createModbusReadInputRegistersRequest = (
  options: ModbusReadRequestOptions = {},
): Uint8Array => {
  const deviceAddress = options.deviceAddress ?? 0x01;
  const startAddress = options.startAddress ?? READ_START_ADDRESS;
  const registerCount = options.registerCount ?? READ_REGISTER_COUNT;

  return appendCrc(
    Uint8Array.from([
      deviceAddress & 0xff,
      READ_INPUT_REGISTERS_FUNCTION_CODE,
      (startAddress >> 8) & 0xff,
      startAddress & 0xff,
      (registerCount >> 8) & 0xff,
      registerCount & 0xff,
    ]),
  );
};

export const createModbusReadHoldingRegistersRequest = (
  options: ModbusReadRequestOptions = {},
): Uint8Array => {
  const deviceAddress = options.deviceAddress ?? 0x01;
  const startAddress = options.startAddress ?? 0x0000;
  const registerCount = options.registerCount ?? 0x0001;

  return appendCrc(
    Uint8Array.from([
      deviceAddress & 0xff,
      READ_HOLDING_REGISTERS_FUNCTION_CODE,
      (startAddress >> 8) & 0xff,
      startAddress & 0xff,
      (registerCount >> 8) & 0xff,
      registerCount & 0xff,
    ]),
  );
};

export const createModbusWriteMultipleRegistersRequest = (
  options: ModbusWriteRegistersRequestOptions,
): Uint8Array => {
  const deviceAddress = options.deviceAddress ?? 0x01;
  const startAddress = options.startAddress & 0xffff;
  const values = options.values ?? [];

  if (values.length === 0) {
    throw new Error("Modbus write requires at least one register value.");
  }
  if (values.length > 123) {
    throw new Error("Modbus write exceeds 123 registers.");
  }

  const dataBytes = new Uint8Array(values.length * 2);
  values.forEach((value, index) => {
    const safeValue = value & 0xffff;
    dataBytes[index * 2] = (safeValue >> 8) & 0xff;
    dataBytes[index * 2 + 1] = safeValue & 0xff;
  });

  const body = new Uint8Array(7 + dataBytes.length);
  body[0] = deviceAddress & 0xff;
  body[1] = WRITE_MULTIPLE_REGISTERS_FUNCTION_CODE;
  body[2] = (startAddress >> 8) & 0xff;
  body[3] = startAddress & 0xff;
  body[4] = (values.length >> 8) & 0xff;
  body[5] = values.length & 0xff;
  body[6] = dataBytes.length & 0xff;
  body.set(dataBytes, 7);

  return appendCrc(body);
};

export const extractModbusSnapshotFrames = (
  buffer: Uint8Array,
  deviceAddress = 0x01,
): {
  frames: Uint8Array[];
  holdingFrames: Uint8Array[];
  writeAckFrames: Uint8Array[];
  exceptionFrames: Uint8Array[];
  rest: Uint8Array;
} => {
  const frames: Uint8Array[] = [];
  const holdingFrames: Uint8Array[] = [];
  const writeAckFrames: Uint8Array[] = [];
  const exceptionFrames: Uint8Array[] = [];
  let offset = 0;

  while (offset < buffer.length) {
    let frameStart = -1;
    for (let index = offset; index < buffer.length; index += 1) {
      if (buffer[index] === deviceAddress) {
        frameStart = index;
        break;
      }
    }

    if (frameStart === -1) {
      return {
        frames,
        holdingFrames,
        writeAckFrames,
        exceptionFrames,
        rest: keepPossibleFrameStart(buffer.slice(offset), deviceAddress),
      };
    }

    if (buffer.length - frameStart < 2) {
      return {
        frames,
        holdingFrames,
        writeAckFrames,
        exceptionFrames,
        rest: buffer.slice(frameStart),
      };
    }

    const functionCode = buffer[frameStart + 1] ?? 0;
    let frameLength = 0;

    if (
      functionCode === READ_INPUT_REGISTERS_FUNCTION_CODE ||
      functionCode === READ_HOLDING_REGISTERS_FUNCTION_CODE
    ) {
      if (buffer.length - frameStart < 3) {
        return {
          frames,
          holdingFrames,
          writeAckFrames,
          exceptionFrames,
          rest: buffer.slice(frameStart),
        };
      }
      const byteCount = buffer[frameStart + 2] ?? 0;
      frameLength = 3 + byteCount + 2;
    } else if (functionCode === WRITE_MULTIPLE_REGISTERS_FUNCTION_CODE) {
      frameLength = 8;
    } else if ((functionCode & MODBUS_EXCEPTION_FUNCTION_MASK) !== 0) {
      frameLength = 5;
    } else {
      if (functionCode === 0x41 || functionCode === 0xc1) {
        return {
          frames,
          holdingFrames,
          writeAckFrames,
          exceptionFrames,
          rest: buffer.slice(frameStart),
        };
      }
      offset = frameStart + 1;
      continue;
    }

    if (buffer.length - frameStart < frameLength) {
      return {
        frames,
        holdingFrames,
        writeAckFrames,
        exceptionFrames,
        rest: buffer.slice(frameStart),
      };
    }

    const frame = buffer.slice(frameStart, frameStart + frameLength);
    if (!validateFrameCrc(frame)) {
      offset = frameStart + 1;
      continue;
    }

    if (functionCode === READ_INPUT_REGISTERS_FUNCTION_CODE) {
      frames.push(frame);
    } else if (functionCode === READ_HOLDING_REGISTERS_FUNCTION_CODE) {
      holdingFrames.push(frame);
    } else if (functionCode === WRITE_MULTIPLE_REGISTERS_FUNCTION_CODE) {
      writeAckFrames.push(frame);
    } else {
      exceptionFrames.push(frame);
    }

    offset = frameStart + frameLength;
  }

  return {
    frames,
    holdingFrames,
    writeAckFrames,
    exceptionFrames,
    rest: new Uint8Array(0),
  };
};

export const parseModbusExceptionFrame = (
  frame: Uint8Array,
): ModbusExceptionFrame | null => {
  if (frame.length !== 5 || !validateFrameCrc(frame)) {
    return null;
  }

  const functionCode = frame[1] ?? 0;
  if ((functionCode & MODBUS_EXCEPTION_FUNCTION_MASK) === 0) {
    return null;
  }

  const exceptionCode = frame[2] ?? 0;
  return {
    deviceAddress: frame[0] ?? 0,
    functionCode,
    exceptionCode,
    exceptionText: getExceptionText(exceptionCode),
    rawFrameHex: bytesToHex(frame),
  };
};

export const getSnapshotPayloadVersion = (frame: Uint8Array): number | null => {
  if (frame.length !== SNAPSHOT_RESPONSE_FRAME_LENGTH) {
    return null;
  }
  if ((frame[1] ?? 0) !== READ_INPUT_REGISTERS_FUNCTION_CODE) {
    return null;
  }
  if ((frame[2] ?? 0) !== SNAPSHOT_RESPONSE_BYTE_COUNT) {
    return null;
  }
  if (!validateFrameCrc(frame)) {
    return null;
  }
  return getRegisterUint16(frame, 0);
};

export const parseModbusSnapshotFrame = (
  frame: Uint8Array,
): ModbusRealtimeSnapshot | null => {
  const payloadVersion = getSnapshotPayloadVersion(frame);
  if (payloadVersion == null) {
    return null;
  }
  if (payloadVersion !== MODBUS_V5_PAYLOAD_VERSION) {
    return null;
  }
  const currentSystemStatusCode = getRegisterUint16(frame, 1);
  const lastSystemStatusCode = getRegisterUint16(frame, 2);
  const faultSeverityCode = getRegisterUint16(frame, 3);
  const systemVoltage = getRegisterUint16(frame, 4) / 10;
  const systemCurrent = getRegisterUint16(frame, 5) / 10;
  const stackVoltage = getRegisterUint16(frame, 6) / 10;
  const stackCurrent = getRegisterUint16(frame, 7) / 10;
  const stackTemperature = getRegisterInt16(frame, 8);
  const hydrogenPressure = getRegisterUint16(frame, 9);
  const fanDuty = getRegisterUint16(frame, 10);
  const valveStatusBits = getRegisterUint16(frame, 11);
  const currentFaultCode = getRegisterUint16(frame, 12);
  const lastFaultCode = getRegisterUint16(frame, 13);
  const dcdcFaultCode = getRegisterUint16(frame, 14);
  const protectSourceCode = getRegisterUint16(frame, 15);
  const protectionTriggerCount = getRegisterUint16(frame, 16);
  const sensorSelfCheckBits = getRegisterUint16(frame, 17);
  const startConditionBits = getRegisterUint16(frame, 18);
  const startBlockReasonCode = getRegisterUint16(frame, 19);
  const resetReasonCode = getRegisterUint16(frame, 20);
  const stateMachineState = getRegisterUint16(frame, 21);
  const stateMachineLast = getRegisterUint16(frame, 22);
  const dcdcEnableCode = getRegisterUint16(frame, 23);
  const dcdcTargetVoltage = getRegisterUint16(frame, 24) / 10;
  const dcdcTargetCurrent = getRegisterUint16(frame, 25) / 10;
  const eventTickHigh = getRegisterUint16(frame, 26);
  const eventTickLow = getRegisterUint16(frame, 27);
  const snapshotStackVoltage = getRegisterUint16(frame, 28) / 10;
  const snapshotStackCurrent = getRegisterUint16(frame, 29) / 10;
  const snapshotDcVoltage = getRegisterUint16(frame, 30) / 10;
  const snapshotDcCurrent = getRegisterUint16(frame, 31) / 10;
  const snapshotStackTemperature = getRegisterInt16(frame, 32);
  const snapshotDcTemperature = getRegisterInt16(frame, 33);
  const snapshotEnvTemperature = getRegisterInt16(frame, 34);
  const snapshotInH2Pressure = getRegisterUint16(frame, 35) / 10;
  const snapshotBottleH2Pressure = getRegisterUint16(frame, 36) / 10;
  const deviceIdHigh = getRegisterUint16(frame, 37);
  const deviceIdLow = getRegisterUint16(frame, 38);
  const hardwareVersionCode = getRegisterUint16(frame, 39);
  const softwareVersionHigh = getRegisterUint16(frame, 40);
  const softwareVersionLow = getRegisterUint16(frame, 41);
  const activeFaultBitsLow = getRegisterUint16(frame, 42);
  const activeFaultBitsHigh = getRegisterUint16(frame, 43);
  const activeFaultBits = ((activeFaultBitsHigh << 16) | activeFaultBitsLow) >>> 0;
  const activeFaultTexts = getActiveFaultTexts(activeFaultBitsLow, activeFaultBitsHigh);
  const purgeOpenCountLow = getRegisterUint16(frame, 44);
  const purgeOpenCountHigh = getRegisterUint16(frame, 45);
  const purgeOpenCount = ((purgeOpenCountHigh << 16) | purgeOpenCountLow) >>> 0;
  const purgeOpenTimeMsLow = getRegisterUint16(frame, 46);
  const purgeOpenTimeMsHigh = getRegisterUint16(frame, 47);
  const purgeOpenTimeMs = ((purgeOpenTimeMsHigh << 16) | purgeOpenTimeMsLow) >>> 0;

  const intakeValveCode = hasBitFlag(valveStatusBits, 0) ? 1 : 0;
  const exhaustValveCode = hasBitFlag(valveStatusBits, 1) ? 1 : 0;
  const protectSourceText = getProtectSourceText(protectSourceCode);
  const startBlockReasonText = getStartBlockReasonText(startBlockReasonCode);
  const resetReasonText = getResetReasonText(resetReasonCode);
  const faultLevelText = getFaultLevelText(faultSeverityCode);
  const deviceIdHex =
    deviceIdHigh.toString(16).toUpperCase().padStart(4, "0") +
    deviceIdLow.toString(16).toUpperCase().padStart(4, "0");

  return {
    deviceAddress: frame[0] ?? 0,
    functionCode: frame[1] ?? 0,
    payloadVersion,
    payloadSupported: payloadVersion === MODBUS_V5_PAYLOAD_VERSION,
    currentSystemStatusCode,
    lastSystemStatusCode,
    systemStateCode: currentSystemStatusCode,
    systemStateText: getSystemStateText(currentSystemStatusCode),
    lastSystemStateText: getSystemStateText(lastSystemStatusCode),
    faultLevelCode: faultSeverityCode,
    faultLevelText,
    faultSeverityCode,
    faultSeverityText: faultLevelText,
    systemPower: Number((systemVoltage * systemCurrent).toFixed(1)),
    systemVoltage,
    systemCurrent,
    stackVoltage,
    stackCurrent,
    stackTemperature,
    hydrogenPressure,
    fanDuty,
    intakeValveCode,
    intakeValveText: intakeValveCode === 1 ? "ON" : "OFF",
    exhaustValveCode,
    exhaustValveText: exhaustValveCode === 1 ? "ON" : "OFF",
    valveStatusBits,
    currentFaultCode,
    lastFaultCode,
    dcdcFaultCode,
    activeFaultBitsLow,
    activeFaultBitsHigh,
    activeFaultBits,
    activeFaultTexts,
    purgeOpenCountLow,
    purgeOpenCountHigh,
    purgeOpenCount,
    purgeOpenTimeMsLow,
    purgeOpenTimeMsHigh,
    purgeOpenTimeMs,
    purgeOpenTimeS: purgeOpenTimeMs / 1000,
    protectSourceCode,
    protectSourceText,
    protectionTriggerCount,
    sensorSelfCheckBits,
    stackTempSensorOk: hasBitFlag(sensorSelfCheckBits, 0),
    inH2PressureSensorOk: hasBitFlag(sensorSelfCheckBits, 1),
    envTempSensorOk: hasBitFlag(sensorSelfCheckBits, 2),
    bottleH2PressureSensorOk: hasBitFlag(sensorSelfCheckBits, 3),
    startConditionBits,
    startBlockReasonCode,
    startBlockReasonText,
    resetReasonCode,
    resetReasonText,
    stateMachineState,
    stateMachineLast,
    dcdcEnableCode,
    dcdcEnableText: dcdcEnableCode !== 0 ? "ENABLED" : "DISABLED",
    dcdcTargetVoltage,
    dcdcTargetCurrent,
    eventTickHigh,
    eventTickLow,
    eventTick: ((eventTickHigh << 16) | eventTickLow) >>> 0,
    snapshotStackVoltage,
    snapshotStackCurrent,
    snapshotDcVoltage,
    snapshotDcCurrent,
    snapshotStackTemperature,
    snapshotDcTemperature,
    snapshotEnvTemperature,
    snapshotInH2Pressure,
    snapshotBottleH2Pressure,
    deviceIdHigh,
    deviceIdLow,
    deviceIdHex,
    hardwareVersionCode,
    hardwareVersionText: toVersionText(hardwareVersionCode),
    softwareVersionHigh,
    softwareVersionLow,
    softwareVersionText:
      `${toSoftwareDigits(softwareVersionHigh)}${toSoftwareDigits(softwareVersionLow)}`,
    rawFrameHex: bytesToHex(frame),
  };
};

export const parseFixtureHexFrames = (text: string): Uint8Array[] =>
  text
    .split(/\r?\n/)
    .map((line) => line.trim())
    .filter((line) => /^(?:[0-9A-Fa-f]{2}\s+)*[0-9A-Fa-f]{2}$/.test(line))
    .map((line) => hexStringToBytes(line));

export const isStartBlocked = (snapshot: ModbusRealtimeSnapshot): boolean =>
  snapshot.startBlockReasonCode !== START_BLOCK_REASON_NONE;
