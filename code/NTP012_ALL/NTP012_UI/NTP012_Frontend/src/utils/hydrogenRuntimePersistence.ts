export const HYDROGEN_RUNTIME_DIR_NAME = "NTP012_hydrogen_runtime";
export const HYDROGEN_RUNTIME_DEFAULT_MASS_G = 150;
export const HYDROGEN_LHV_WH_PER_G = 33.33;
export const HYDROGEN_RUNTIME_MAX_INTEGRATION_GAP_MS = 2000;

type BrowserFileWritable = {
  write: (data: BlobPart) => Promise<void>;
  close: () => Promise<void>;
};

export type BrowserFileHandle = {
  createWritable: () => Promise<BrowserFileWritable>;
};

export type BrowserDirectoryHandle = {
  name?: string;
  getDirectoryHandle: (
    name: string,
    options?: { create?: boolean },
  ) => Promise<BrowserDirectoryHandle>;
  getFileHandle: (
    name: string,
    options?: { create?: boolean },
  ) => Promise<BrowserFileHandle>;
};

type BrowserDirectoryPickerWindow = Window & {
  showDirectoryPicker?: (options?: { mode?: "read" | "readwrite" }) => Promise<BrowserDirectoryHandle>;
};

export interface HydrogenRuntimeManualConfig {
  hydrogenBottleMassG: number;
  bottleWeightBeforeG: number | null;
  bottleWeightAfterG: number | null;
  loadMode: string;
  loadResistanceOhm: number | null;
  loadCurrentA: number | null;
  loadPowerW: number | null;
}

export interface HydrogenRuntimeFaultRecord {
  timestampMs: number;
  isoTime: string;
  key: string;
  type: "fault" | "dcdc" | "protect" | "bitmask";
  text: string;
}

export interface HydrogenRuntimeSample {
  timestampMs: number;
  isoTime: string;
  cycleElapsedS: number;
  dtSincePreviousS: number;
  dataBreak: boolean;
  systemStatus: string;
  targetVoltage: number;
  inputCurrentLimit: number;
  systemVoltage: number;
  systemCurrent: number;
  systemPower: number;
  stackVoltage: number;
  stackCurrent: number;
  stackPower: number;
  stackTemperature: number;
  hydrogenPressure: number;
  fanDuty: number;
  intakeValveState: string;
  exhaustValveState: string;
  valveStatusBits: number;
  purgeOpenCount: number;
  purgeOpenTimeMs: number;
  purgeOpenTimeS: number;
  currentFaultCode: number;
  lastFaultCode: number;
  dcdcFaultCode: number;
  activeFaultBits: number;
  activeFaultSummary: string;
  protectSource: string;
  protectionTriggerCount: number;
  dcdcTargetVoltage: number;
  dcdcTargetCurrent: number;
}

export interface HydrogenRuntimeSessionFile {
  id: string;
  csvFileName: string;
  jsonFileName: string;
  startMs: number;
  endMs: number | null;
  endReason: string;
  runningDurationMs: number;
  outputEnergyWh: number;
  stackEnergyWh: number;
  averageOutputVoltage: number;
  averageOutputCurrent: number;
  averageOutputPower: number;
  outputVoltageWeightedMs: number;
  outputCurrentWeightedMs: number;
  targetVoltageDurationMs: Record<string, number>;
  purgeOpenCountStart: number | null;
  purgeOpenCountEnd: number | null;
  purgeOpenCountDelta: number;
  purgeOpenTimeMsStart: number | null;
  purgeOpenTimeMsEnd: number | null;
  purgeOpenTimeMsDelta: number;
  dataBreakCount: number;
  manualConfig: HydrogenRuntimeManualConfig;
  faultRecords: HydrogenRuntimeFaultRecord[];
  samples: HydrogenRuntimeSample[];
}

export interface HydrogenRuntimeSessionSummary {
  id: string;
  csvFileName: string;
  jsonFileName: string;
  startTime: string;
  endTime: string;
  endReason: string;
  cycleDurationS: number;
  runningDurationS: number;
  outputEnergyWh: number;
  stackEnergyWh: number;
  averageOutputVoltage: number;
  averageOutputCurrent: number;
  averageOutputPower: number;
  hydrogenBottleMassG: number;
  bottleWeightBeforeG: number | null;
  bottleWeightAfterG: number | null;
  hydrogenConsumedG: number | null;
  hydrogenEnergyWh: number | null;
  efficiency: number | null;
  bottleTotalEfficiency: number | null;
  purgeOpenCountDelta: number;
  purgeOpenTimeSDelta: number;
  dataBreakCount: number;
  targetVoltageDurationS: Record<string, number>;
  loadMode: string;
  loadResistanceOhm: number | null;
  loadCurrentA: number | null;
  loadPowerW: number | null;
  faultRecordCount: number;
}

export interface HydrogenRuntimeCsvFile {
  fileName: string;
  content: string;
  segmentIndex: number;
  segmentCount: number;
  sampleCount: number;
}

const hydrogenRuntimeCsvSegmentMs = 60 * 60 * 1000;

const hydrogenRuntimeColumns: Array<{
  key: keyof HydrogenRuntimeSample;
  header: string;
}> = [
  { key: "timestampMs", header: "timestamp_ms" },
  { key: "isoTime", header: "iso_time" },
  { key: "cycleElapsedS", header: "cycle_elapsed_s" },
  { key: "dtSincePreviousS", header: "dt_since_previous_s" },
  { key: "dataBreak", header: "data_break" },
  { key: "systemStatus", header: "system_status" },
  { key: "targetVoltage", header: "target_output_voltage_v" },
  { key: "inputCurrentLimit", header: "input_current_limit_a" },
  { key: "systemVoltage", header: "output_voltage_v" },
  { key: "systemCurrent", header: "output_current_a" },
  { key: "systemPower", header: "output_power_w" },
  { key: "stackVoltage", header: "stack_voltage_v" },
  { key: "stackCurrent", header: "stack_current_a" },
  { key: "stackPower", header: "stack_power_w" },
  { key: "stackTemperature", header: "stack_temperature_c" },
  { key: "hydrogenPressure", header: "hydrogen_pressure_kpa" },
  { key: "fanDuty", header: "fan_duty_pct" },
  { key: "intakeValveState", header: "intake_valve_state" },
  { key: "exhaustValveState", header: "purge_valve_state" },
  { key: "valveStatusBits", header: "valve_status_bits" },
  { key: "purgeOpenCount", header: "purge_open_count" },
  { key: "purgeOpenTimeMs", header: "purge_open_time_ms" },
  { key: "purgeOpenTimeS", header: "purge_open_time_s" },
  { key: "currentFaultCode", header: "current_fault_code" },
  { key: "lastFaultCode", header: "last_fault_code" },
  { key: "dcdcFaultCode", header: "dcdc_fault_code" },
  { key: "activeFaultBits", header: "active_fault_bits" },
  { key: "activeFaultSummary", header: "active_fault_summary" },
  { key: "protectSource", header: "protect_source" },
  { key: "protectionTriggerCount", header: "protection_trigger_count" },
  { key: "dcdcTargetVoltage", header: "dcdc_target_voltage_v" },
  { key: "dcdcTargetCurrent", header: "dcdc_input_current_target_a" },
];

const escapeCsvValue = (value: unknown): string => {
  const text = String(value ?? "");
  if (!/[",\r\n]/.test(text)) return text;
  return `"${text.replace(/"/g, '""')}"`;
};

const roundTo = (value: number, digits: number): number =>
  Number(value.toFixed(digits));

const formatIsoTime = (timestampMs: number): string => new Date(timestampMs).toISOString();

const toDurationSecondsMap = (durations: Record<string, number>): Record<string, number> =>
  Object.fromEntries(
    Object.entries(durations)
      .sort(([left], [right]) => Number(left) - Number(right))
      .map(([voltage, durationMs]) => [voltage, roundTo(durationMs / 1000, 1)]),
  );

const formatVoltageDurations = (durations: Record<string, number>): string =>
  Object.entries(toDurationSecondsMap(durations))
    .map(([voltage, durationS]) => `${voltage}V=${durationS.toFixed(1)}s`)
    .join("; ");

const getHourlyCsvFileName = (firstCsvFileName: string, segmentIndex: number): string => {
  const hourSuffix = `_hour_${String(segmentIndex).padStart(3, "0")}.csv`;
  if (firstCsvFileName.endsWith("_hour_001.csv")) {
    return firstCsvFileName.replace(/_hour_001\.csv$/, hourSuffix);
  }
  return firstCsvFileName.replace(/\.csv$/i, hourSuffix);
};

const splitHydrogenRuntimePath = (fileName: string): string[] => {
  const parts = fileName
    .replace(/\\/g, "/")
    .split("/")
    .map((part) => part.trim());
  const invalidPart = parts.find(
    (part) => part === "" || part === "." || part === ".." || /[<>:"|?*\x00-\x1f]/.test(part),
  );
  if (!parts.length || invalidPart != null) {
    throw new Error("耗氢记录文件路径无效。");
  }
  const leafName = parts[parts.length - 1]!.toLowerCase();
  if (!leafName.endsWith(".csv") && !leafName.endsWith(".json")) {
    throw new Error("耗氢记录文件必须是 CSV 或 JSON。");
  }
  return parts;
};

const calculateHydrogenConsumedG = (
  manualConfig: HydrogenRuntimeManualConfig,
): number | null => {
  const before = manualConfig.bottleWeightBeforeG;
  const after = manualConfig.bottleWeightAfterG;
  if (before == null || after == null) return null;
  const consumed = before - after;
  return consumed > 0 ? roundTo(consumed, 3) : null;
};

export const isHydrogenRuntimePersistenceSupported = (): boolean =>
  typeof window !== "undefined" &&
  typeof (window as BrowserDirectoryPickerWindow).showDirectoryPicker === "function";

export const pickHydrogenRuntimeRootDirectory = async (): Promise<BrowserDirectoryHandle> => {
  const picker = (window as BrowserDirectoryPickerWindow).showDirectoryPicker;
  if (!picker) {
    throw new Error("当前浏览器不支持目录写入，请使用 Chrome / Edge。");
  }
  return picker({ mode: "readwrite" });
};

export const buildHydrogenRuntimeSummary = (
  session: HydrogenRuntimeSessionFile,
): HydrogenRuntimeSessionSummary => {
  const endMs = session.endMs ?? session.samples[session.samples.length - 1]?.timestampMs ?? session.startMs;
  const hydrogenConsumedG = calculateHydrogenConsumedG(session.manualConfig);
  const hydrogenEnergyWh =
    hydrogenConsumedG == null ? null : roundTo(hydrogenConsumedG * HYDROGEN_LHV_WH_PER_G, 4);
  const efficiency =
    hydrogenEnergyWh == null || hydrogenEnergyWh <= 0
      ? null
      : roundTo(session.outputEnergyWh / hydrogenEnergyWh, 6);
  return {
    id: session.id,
    csvFileName: session.csvFileName,
    jsonFileName: session.jsonFileName,
    startTime: formatIsoTime(session.startMs),
    endTime: session.endMs == null ? "running" : formatIsoTime(endMs),
    endReason: session.endReason,
    cycleDurationS: roundTo((endMs - session.startMs) / 1000, 1),
    runningDurationS: roundTo(session.runningDurationMs / 1000, 1),
    outputEnergyWh: roundTo(session.outputEnergyWh, 4),
    stackEnergyWh: roundTo(session.stackEnergyWh, 4),
    averageOutputVoltage: roundTo(session.averageOutputVoltage, 3),
    averageOutputCurrent: roundTo(session.averageOutputCurrent, 3),
    averageOutputPower: roundTo(session.averageOutputPower, 3),
    hydrogenBottleMassG: session.manualConfig.hydrogenBottleMassG,
    bottleWeightBeforeG: session.manualConfig.bottleWeightBeforeG,
    bottleWeightAfterG: session.manualConfig.bottleWeightAfterG,
    hydrogenConsumedG,
    hydrogenEnergyWh,
    efficiency,
    bottleTotalEfficiency: null,
    purgeOpenCountDelta: session.purgeOpenCountDelta,
    purgeOpenTimeSDelta: roundTo(session.purgeOpenTimeMsDelta / 1000, 3),
    dataBreakCount: session.dataBreakCount,
    targetVoltageDurationS: toDurationSecondsMap(session.targetVoltageDurationMs),
    loadMode: session.manualConfig.loadMode,
    loadResistanceOhm: session.manualConfig.loadResistanceOhm,
    loadCurrentA: session.manualConfig.loadCurrentA,
    loadPowerW: session.manualConfig.loadPowerW,
    faultRecordCount: session.faultRecords.length,
  };
};

export const buildHydrogenRuntimeCsv = (
  session: HydrogenRuntimeSessionFile,
  samples: HydrogenRuntimeSample[] = session.samples,
  segmentInfo?: {
    index: number;
    count: number;
    startMs: number;
    endMs: number;
  },
): string => {
  const summary = buildHydrogenRuntimeSummary(session);
  const metadataRows = [
    ["# file_type", "NTP012 hydrogen efficiency runtime samples"],
    ["# hydrogen_lhv_wh_per_g", HYDROGEN_LHV_WH_PER_G],
    ["# session_id", summary.id],
    ["# csv_segment_index", segmentInfo?.index ?? 1],
    ["# csv_segment_count", segmentInfo?.count ?? 1],
    ["# csv_segment_start_time", segmentInfo ? formatIsoTime(segmentInfo.startMs) : summary.startTime],
    ["# csv_segment_end_time", segmentInfo ? formatIsoTime(segmentInfo.endMs) : summary.endTime],
    ["# start_time", summary.startTime],
    ["# end_time", summary.endTime],
    ["# end_reason", summary.endReason],
    ["# cycle_duration_s", summary.cycleDurationS],
    ["# system_running_duration_s", summary.runningDurationS],
    ["# target_voltage_duration_s", formatVoltageDurations(session.targetVoltageDurationMs)],
    ["# output_energy_wh", summary.outputEnergyWh],
    ["# stack_energy_wh", summary.stackEnergyWh],
    ["# avg_output_voltage_v", summary.averageOutputVoltage],
    ["# avg_output_current_a", summary.averageOutputCurrent],
    ["# avg_output_power_w", summary.averageOutputPower],
    ["# hydrogen_bottle_mass_g", summary.hydrogenBottleMassG],
    ["# bottle_weight_before_g", summary.bottleWeightBeforeG ?? ""],
    ["# bottle_weight_after_g", summary.bottleWeightAfterG ?? ""],
    ["# hydrogen_consumed_g", summary.hydrogenConsumedG ?? ""],
    ["# hydrogen_energy_wh", summary.hydrogenEnergyWh ?? ""],
    ["# efficiency", summary.efficiency ?? ""],
    ["# bottle_total_efficiency", summary.bottleTotalEfficiency ?? ""],
    ["# purge_open_count_delta", summary.purgeOpenCountDelta],
    ["# purge_open_time_s_delta", summary.purgeOpenTimeSDelta],
    ["# data_break_count", summary.dataBreakCount],
    ["# load_mode", summary.loadMode],
    ["# load_resistance_ohm", summary.loadResistanceOhm ?? ""],
    ["# load_current_a", summary.loadCurrentA ?? ""],
    ["# load_power_w", summary.loadPowerW ?? ""],
  ].map((row) => row.map(escapeCsvValue).join(","));

  const header = hydrogenRuntimeColumns.map((column) => column.header).join(",");
  const rows = samples.map((sample) =>
    hydrogenRuntimeColumns
      .map((column) => escapeCsvValue(sample[column.key]))
      .join(","),
  );

  return [...metadataRows, header, ...rows].join("\r\n");
};

export const buildHydrogenRuntimeCsvFiles = (
  session: HydrogenRuntimeSessionFile,
): HydrogenRuntimeCsvFile[] => {
  if (!session.samples.length) {
    return [
      {
        fileName: session.csvFileName,
        content: buildHydrogenRuntimeCsv(session, []),
        segmentIndex: 1,
        segmentCount: 1,
        sampleCount: 0,
      },
    ];
  }

  const samplesBySegment = new Map<number, HydrogenRuntimeSample[]>();
  session.samples.forEach((sample) => {
    const elapsedMs = Math.max(0, sample.timestampMs - session.startMs);
    const segmentIndex = Math.floor(elapsedMs / hydrogenRuntimeCsvSegmentMs) + 1;
    const segmentSamples = samplesBySegment.get(segmentIndex) ?? [];
    segmentSamples.push(sample);
    samplesBySegment.set(segmentIndex, segmentSamples);
  });

  const segmentIndexes = [...samplesBySegment.keys()].sort((left, right) => left - right);
  const segmentCount = segmentIndexes.length;
  return segmentIndexes.map((segmentIndex) => {
    const segmentSamples = samplesBySegment.get(segmentIndex) ?? [];
    const segmentStartMs = session.startMs + (segmentIndex - 1) * hydrogenRuntimeCsvSegmentMs;
    const segmentEndMs =
      segmentSamples[segmentSamples.length - 1]?.timestampMs ??
      Math.min(segmentStartMs + hydrogenRuntimeCsvSegmentMs, session.endMs ?? segmentStartMs);
    return {
      fileName: getHourlyCsvFileName(session.csvFileName, segmentIndex),
      content: buildHydrogenRuntimeCsv(session, segmentSamples, {
        index: segmentIndex,
        count: segmentCount,
        startMs: segmentStartMs,
        endMs: segmentEndMs,
      }),
      segmentIndex,
      segmentCount,
      sampleCount: segmentSamples.length,
    };
  });
};

export const buildHydrogenRuntimeJson = (session: HydrogenRuntimeSessionFile): string =>
  JSON.stringify(
    {
      summary: buildHydrogenRuntimeSummary(session),
      faultRecords: session.faultRecords,
      samples: session.samples,
    },
    null,
    2,
  );

export const writeHydrogenRuntimeSessionFile = async (
  rootDirectory: BrowserDirectoryHandle,
  fileName: string,
  content: string,
): Promise<void> => {
  let outputDirectory = await rootDirectory.getDirectoryHandle(HYDROGEN_RUNTIME_DIR_NAME, {
    create: true,
  });
  const pathParts = splitHydrogenRuntimePath(fileName);
  const leafName = pathParts[pathParts.length - 1]!;
  for (const directoryName of pathParts.slice(0, -1)) {
    outputDirectory = await outputDirectory.getDirectoryHandle(directoryName, {
      create: true,
    });
  }
  const fileHandle = await outputDirectory.getFileHandle(leafName, { create: true });
  const writable = await fileHandle.createWritable();
  await writable.write(new Blob([content], { type: "text/plain;charset=utf-8" }));
  await writable.close();
};

export const writeHydrogenRuntimeSessionToLocalService = async (
  fileName: string,
  content: string,
  mimeType: string,
): Promise<void> => {
  const baseUrl =
    typeof window !== "undefined" && window.location.port === "18080"
      ? ""
      : "http://127.0.0.1:18080";
  const response = await fetch(
    `${baseUrl}/api/hydrogen-runtime?file=${encodeURIComponent(fileName)}`,
    {
      method: "PUT",
      headers: { "content-type": mimeType },
      body: content,
    },
  );
  if (!response.ok) {
    throw new Error(`本地服务写入失败：HTTP ${response.status}`);
  }
};
