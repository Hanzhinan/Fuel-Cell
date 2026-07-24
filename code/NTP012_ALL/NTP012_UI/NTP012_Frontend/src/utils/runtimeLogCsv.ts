import type { RuntimeLogRecord } from "../api/types";

type RuntimeLogColumn = {
  key: keyof RuntimeLogRecord;
  header: string;
};

const runtimeLogColumns: RuntimeLogColumn[] = [
  { key: "timestampMs", header: "timestamp_ms" },
  { key: "systemStatus", header: "system_status" },
  { key: "lastSystemStatus", header: "last_system_status" },
  { key: "faultSeverity", header: "fault_severity" },
  { key: "systemVoltage", header: "system_voltage_v" },
  { key: "systemCurrent", header: "system_current_a" },
  { key: "stackVoltage", header: "stack_voltage_v" },
  { key: "stackCurrent", header: "stack_current_a" },
  { key: "stackTemperature", header: "stack_temperature_c" },
  { key: "hydrogenPressure", header: "hydrogen_pressure_kpa" },
  { key: "fanDuty", header: "fan_duty_pct" },
  { key: "valveStatusBits", header: "valve_status_bits" },
  { key: "currentFaultCode", header: "current_fault_code" },
  { key: "lastFaultCode", header: "last_fault_code" },
  { key: "dcdcFaultCode", header: "dcdc_fault_code" },
  { key: "activeFaultBitsLow", header: "active_fault_bits_low" },
  { key: "activeFaultBitsHigh", header: "active_fault_bits_high" },
  { key: "activeFaultBits", header: "active_fault_bits" },
  { key: "activeFaultSummary", header: "active_fault_summary" },
  { key: "purgeOpenCount", header: "purge_open_count" },
  { key: "purgeOpenTimeMs", header: "purge_open_time_ms" },
  { key: "purgeOpenTimeS", header: "purge_open_time_s" },
  { key: "protectSource", header: "protect_source" },
  { key: "protectionTriggerCount", header: "protection_trigger_count" },
  { key: "stateMachineState", header: "state_machine_state" },
  { key: "stateMachineLast", header: "state_machine_last" },
  { key: "dcdcEnable", header: "dcdc_enable" },
  { key: "resetReason", header: "reset_reason" },
];

const numericKeys = new Set<keyof RuntimeLogRecord>([
  "timestampMs",
  "systemVoltage",
  "systemCurrent",
  "stackVoltage",
  "stackCurrent",
  "stackTemperature",
  "hydrogenPressure",
  "fanDuty",
  "valveStatusBits",
  "currentFaultCode",
  "lastFaultCode",
  "dcdcFaultCode",
  "activeFaultBitsLow",
  "activeFaultBitsHigh",
  "activeFaultBits",
  "purgeOpenCount",
  "purgeOpenTimeMs",
  "purgeOpenTimeS",
  "protectionTriggerCount",
  "stateMachineState",
  "stateMachineLast",
  "dcdcEnable",
]);

const columnByHeader = new Map(runtimeLogColumns.map((column) => [column.header, column.key]));

const escapeCsvValue = (value: unknown): string => {
  const text = String(value ?? "");
  if (!/[",\r\n]/.test(text)) return text;
  return `"${text.replace(/"/g, '""')}"`;
};

const parseCsvLine = (line: string): string[] => {
  const values: string[] = [];
  let current = "";
  let quoted = false;

  for (let index = 0; index < line.length; index += 1) {
    const char = line[index];
    const next = line[index + 1];

    if (char === '"' && quoted && next === '"') {
      current += '"';
      index += 1;
      continue;
    }

    if (char === '"') {
      quoted = !quoted;
      continue;
    }

    if (char === "," && !quoted) {
      values.push(current);
      current = "";
      continue;
    }

    current += char;
  }

  values.push(current);
  return values;
};

const toNumber = (value: string | undefined): number => {
  const parsed = Number(value);
  return Number.isFinite(parsed) ? parsed : 0;
};

export const buildRuntimeLogCsv = (records: RuntimeLogRecord[]): string => {
  const header = runtimeLogColumns.map((column) => column.header).join(",");
  const rows = records.map((record) =>
    runtimeLogColumns
      .map((column) => escapeCsvValue(record[column.key]))
      .join(","),
  );
  return [header, ...rows].join("\r\n");
};

export const parseRuntimeLogCsv = (text: string): RuntimeLogRecord[] => {
  const lines = text
    .replace(/^\uFEFF/, "")
    .split(/\r?\n/)
    .filter((line) => line.trim().length > 0);

  if (lines.length < 2) return [];

  const headers = parseCsvLine(lines[0] ?? "");
  const keyByIndex = headers.map((header) => columnByHeader.get(header.trim()) ?? null);

  return lines.slice(1).map((line) => {
    const values = parseCsvLine(line);
    const record: RuntimeLogRecord = {
      timestampMs: 0,
      systemStatus: "",
      lastSystemStatus: "",
      faultSeverity: "",
      systemVoltage: 0,
      systemCurrent: 0,
      stackVoltage: 0,
      stackCurrent: 0,
      stackTemperature: 0,
      hydrogenPressure: 0,
      fanDuty: 0,
      valveStatusBits: 0,
      currentFaultCode: 0,
      lastFaultCode: 0,
      dcdcFaultCode: 0,
      activeFaultBitsLow: 0,
      activeFaultBitsHigh: 0,
      activeFaultBits: 0,
      activeFaultSummary: "",
      purgeOpenCount: 0,
      purgeOpenTimeMs: 0,
      purgeOpenTimeS: 0,
      protectSource: "",
      protectionTriggerCount: 0,
      stateMachineState: 0,
      stateMachineLast: 0,
      dcdcEnable: 0,
      resetReason: "",
    };

    keyByIndex.forEach((key, index) => {
      if (!key) return;
      const value = values[index] ?? "";
      if (numericKeys.has(key)) {
        (record[key] as number) = toNumber(value);
        return;
      }
      (record[key] as string) = value;
    });

    return record;
  });
};
