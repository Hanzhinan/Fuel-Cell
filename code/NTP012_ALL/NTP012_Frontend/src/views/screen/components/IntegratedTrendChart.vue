<template>
  <section class="integrated-trend-card">
    <div class="integrated-trend-head">
      <div>
        <h2>综合趋势曲线</h2>
        <p>{{ mode === "normalized" ? "中间内容区滚动到底部展示；左侧导航和底部快捷操作固定不动" : "真实分轴：每组使用自己的真实单位和 Y 轴，全部共用同一条时间 X 轴" }}</p>
      </div>
      <div class="integrated-toolbar" aria-label="综合趋势曲线模式">
        <button
          type="button"
          :class="{ 'is-paused': isPaused }"
          @click="togglePause"
        >
          {{ isPaused ? "恢复" : "暂停" }}
        </button>
        <button
          type="button"
          :class="{ 'is-active': mode === 'normalized' }"
          @click="mode = 'normalized'"
        >
          归一化同屏
        </button>
        <button
          type="button"
          :class="{ 'is-active': mode === 'real' }"
          @click="mode = 'real'"
        >
          真实分轴
        </button>
        <span>10分钟</span>
        <span class="fault-window" :class="{ 'is-active': faultCode > 0 }">故障窗</span>
      </div>
    </div>

    <div v-if="mode === 'normalized'" class="series-picker">
      <strong>显示曲线（默认全选）</strong>
      <label v-for="item in data.series" :key="item.key" class="series-chip">
        <input v-model="visibleKeys" type="checkbox" :value="item.key" />
        <i :style="{ backgroundColor: item.color }"></i>
        <span>{{ item.name }}</span>
      </label>
    </div>

    <div class="integrated-body" :class="{ 'is-real': mode === 'real' }">
      <div class="chart-shell" :class="{ 'is-real': mode === 'real' }">
        <p v-if="mode === 'normalized'" class="axis-note">Y轴：0-100%，用于趋势对比；悬浮提示显示真实值</p>
        <div v-if="!hasTrendData" class="integrated-empty">等待实时数据</div>
        <div ref="chartEl" class="integrated-chart"></div>
      </div>
      <div v-if="mode === 'real'" class="real-legend-column">
        <div v-for="group in realLegendGroups" :key="group.key" class="real-legend-row">
          <span v-for="item in group.series" :key="item.key">
            <i :style="{ backgroundColor: item.color }"></i>{{ item.name }}
          </span>
        </div>
      </div>
    </div>

    <div v-if="mode === 'normalized' && hasTrendData" class="latest-strip">
      <span v-for="item in latestCards" :key="item.key">
        <i :style="{ backgroundColor: item.color }"></i>
        <b>{{ item.name }}</b>
        <strong>{{ item.value }} {{ item.unit }}</strong>
      </span>
    </div>
  </section>
</template>

<script setup lang="ts">
import { computed, nextTick, onBeforeUnmount, onMounted, ref, watch } from "vue";
import { LineChart } from "echarts/charts";
import {
  DataZoomComponent,
  GridComponent,
  LegendComponent,
  MarkLineComponent,
  TooltipComponent,
} from "echarts/components";
import { init, use, type ECharts, type EChartsCoreOption } from "echarts/core";
import { CanvasRenderer } from "echarts/renderers";
import type {
  IntegratedTrendData,
  IntegratedTrendGroup,
  IntegratedTrendSeries,
} from "../../../api/types";

use([CanvasRenderer, DataZoomComponent, GridComponent, LegendComponent, LineChart, MarkLineComponent, TooltipComponent]);

type ModeKey = "normalized" | "real";

interface RealGroupConfig {
  key: IntegratedTrendGroup;
  name: string;
  unit: string;
  min: number;
  max: number;
  interval: number;
  minSpan: number;
  lowerPadding: number;
  upperPadding: number;
  precision: number;
}

const props = defineProps<{
  data: IntegratedTrendData;
  faultCode: number;
}>();

const realGroups: RealGroupConfig[] = [
  { key: "voltage", name: "电压", unit: "V", min: 0, max: 80, interval: 20, minSpan: 4, lowerPadding: 2, upperPadding: 3, precision: 1 },
  { key: "current", name: "电流", unit: "A", min: 0, max: 35, interval: 10, minSpan: 3, lowerPadding: 1, upperPadding: 1.5, precision: 1 },
  { key: "pressure", name: "供氢压力", unit: "kPa", min: 0, max: 200, interval: 50, minSpan: 40, lowerPadding: 10, upperPadding: 10, precision: 0 },
  { key: "fan", name: "风扇", unit: "%", min: 0, max: 100, interval: 50, minSpan: 30, lowerPadding: 8, upperPadding: 8, precision: 0 },
  { key: "power", name: "功率", unit: "W", min: 0, max: 420, interval: 100, minSpan: 80, lowerPadding: 20, upperPadding: 20, precision: 0 },
  { key: "temperature", name: "温度", unit: "℃", min: 0, max: 100, interval: 50, minSpan: 20, lowerPadding: 5, upperPadding: 8, precision: 0 },
];

const latestCardKeys = [
  "systemVoltage",
  "stackCurrent",
  "hydrogenPressure",
  "fanDuty",
  "systemPower",
];

const chartEl = ref<HTMLDivElement | null>(null);
const mode = ref<ModeKey>("normalized");
const isPaused = ref(false);
const visibleKeys = ref<string[]>([]);
const knownKeys = ref<string[]>([]);
const zoomRange = ref({ start: 0, end: 100 });
let chart: ECharts | null = null;
let renderFrame: number | null = null;
let renderedMode: ModeKey | null = null;

const hasTrendData = computed(() =>
  props.data.categories.length > 0 && props.data.series.some((item) => item.data.length > 0),
);

const visibleKeySet = computed(() => new Set(visibleKeys.value));

const normalizedSeries = computed(() =>
  props.data.series.filter((item) => visibleKeySet.value.has(item.key)),
);

const realLegendGroups = computed(() =>
  realGroups.map((group) => ({
    ...group,
    series: props.data.series.filter((item) => item.group === group.key),
  })),
);

const latestCards = computed(() =>
  latestCardKeys
    .map((key) => props.data.series.find((item) => item.key === key))
    .filter((item): item is IntegratedTrendSeries => item != null)
    .map((item) => {
      const value = item.data[item.data.length - 1];
      return {
        key: item.key,
        name: item.name,
        unit: item.unit,
        color: item.color,
        value: Number.isFinite(value) ? Number(value).toFixed(1) : "--",
      };
    }),
);

const faultCodeLabel = computed(() =>
  `0x${props.faultCode.toString(16).toUpperCase().padStart(4, "0")}`,
);

const normalizeValue = (value: number, max: number): number => {
  if (!Number.isFinite(value) || max <= 0) return 0;
  const percent = (value / max) * 100;
  return Number(Math.max(0, Math.min(100, percent)).toFixed(1));
};

const getAxisInterval = (categories: string[]): number => {
  const visibleCount = 8;
  return categories.length > visibleCount ? Math.ceil(categories.length / visibleCount) - 1 : 0;
};

const formatValue = (value: number | undefined, unit: string): string =>
  Number.isFinite(value) ? `${Number(value).toFixed(1)} ${unit}` : `-- ${unit}`;

const roundAxisValue = (value: number, precision: number, direction: "down" | "up"): number => {
  const factor = 10 ** precision;
  const rounded = direction === "down"
    ? Math.floor(value * factor)
    : Math.ceil(value * factor);
  return Number((rounded / factor).toFixed(precision));
};

const formatAxisValue = (value: number, precision: number): string =>
  precision === 0 ? String(Math.round(value)) : Number(value).toFixed(precision);

const isFiniteNumber = (value: number | undefined): value is number =>
  typeof value === "number" && Number.isFinite(value);

const formatElapsedDuration = (durationMs: number): string => {
  const safeSeconds = Math.max(0, Math.round(durationMs / 1000));
  const minutes = Math.floor(safeSeconds / 60);
  const seconds = safeSeconds % 60;
  if (minutes <= 0) return `${seconds}s`;
  const hours = Math.floor(minutes / 60);
  const restMinutes = minutes % 60;
  if (hours <= 0) return `${minutes}m${seconds.toString().padStart(2, "0")}s`;
  return `${hours}h${restMinutes.toString().padStart(2, "0")}m`;
};

const formatZoomLabel = (value: number | string, valueText?: string): string => {
  const categories = props.data.categories;
  const timestamps = props.data.timestamps ?? [];
  const numericIndex = typeof value === "number" ? Math.round(value) : categories.indexOf(String(value));
  if (numericIndex < 0 || numericIndex >= categories.length) return valueText ?? String(value);

  if (timestamps.length === categories.length) {
    const startTimestamp = timestamps[0] ?? 0;
    const currentTimestamp = timestamps[numericIndex] ?? startTimestamp;
    return numericIndex === 0 ? "0s" : formatElapsedDuration(currentTimestamp - startTimestamp);
  }

  return numericIndex === 0 ? "0" : `${numericIndex}`;
};

const getZoomedIndices = (length: number): number[] => {
  if (length <= 0) return [];
  const lastIndex = length - 1;
  const startIndex = Math.max(0, Math.floor((zoomRange.value.start / 100) * lastIndex));
  const endIndex = Math.min(lastIndex, Math.ceil((zoomRange.value.end / 100) * lastIndex));
  if (endIndex < startIndex) return [startIndex];
  return Array.from({ length: endIndex - startIndex + 1 }, (_, index) => startIndex + index);
};

const getDynamicRealAxis = (group: RealGroupConfig) => {
  const indices = getZoomedIndices(props.data.categories.length);
  const values = props.data.series
    .filter((item) => item.group === group.key)
    .flatMap((item) => indices.map((index) => item.data[index]))
    .filter(isFiniteNumber);

  if (!values.length) {
    return {
      min: group.min,
      max: group.max,
      interval: group.interval,
      minText: formatAxisValue(group.min, group.precision),
      maxText: formatAxisValue(group.max, group.precision),
      precision: group.precision,
    };
  }

  let axisMin = Math.min(...values) - group.lowerPadding;
  let axisMax = Math.max(...values) + group.upperPadding;
  axisMin = Math.max(0, axisMin);

  if (axisMax - axisMin < group.minSpan) {
    const center = (axisMin + axisMax) / 2;
    axisMin = Math.max(0, center - group.minSpan / 2);
    axisMax = axisMin + group.minSpan;
  }

  axisMin = roundAxisValue(axisMin, group.precision, "down");
  axisMax = roundAxisValue(axisMax, group.precision, "up");
  if (axisMax <= axisMin) {
    axisMax = Number((axisMin + Math.max(group.interval, 1)).toFixed(group.precision));
  }

  const interval = Number(((axisMax - axisMin) / 2).toFixed(group.precision + 2));
  return {
    min: axisMin,
    max: axisMax,
    interval,
    minText: formatAxisValue(axisMin, group.precision),
    maxText: formatAxisValue(axisMax, group.precision),
    precision: group.precision,
  };
};

const buildFaultMarkLine = (categories: string[]) => {
  if (props.faultCode <= 0 || !categories.length) return undefined;
  return {
    symbol: "none",
    silent: true,
    data: [
      {
        xAxis: categories[categories.length - 1],
        lineStyle: { color: "#ff4d4f", width: 1.6 },
        label: {
          show: true,
          formatter: faultCodeLabel.value,
          color: "#ef3d32",
          backgroundColor: "#fff1f0",
          borderRadius: 6,
          padding: [4, 8],
          fontWeight: 800,
        },
      },
    ],
  };
};

const handleDataZoom = (event: unknown) => {
  const payload = event as {
    start?: number;
    end?: number;
    batch?: Array<{ start?: number; end?: number }>;
  };
  const range = payload.batch?.[0] ?? payload;
  if (typeof range.start !== "number" || typeof range.end !== "number") return;
  const nextRange = {
    start: Number(range.start.toFixed(2)),
    end: Number(range.end.toFixed(2)),
  };
  if (nextRange.start === zoomRange.value.start && nextRange.end === zoomRange.value.end) return;
  zoomRange.value = {
    start: nextRange.start,
    end: nextRange.end,
  };
};

const togglePause = (): void => {
  isPaused.value = !isPaused.value;
  if (isPaused.value && renderFrame != null) {
    window.cancelAnimationFrame(renderFrame);
    renderFrame = null;
    return;
  }
  if (!isPaused.value) {
    scheduleRender();
  }
};

const buildDataZoom = (xAxisIndex: number | number[]) =>
  hasTrendData.value
    ? [
        {
          type: "inside",
          xAxisIndex,
          start: zoomRange.value.start,
          end: zoomRange.value.end,
          zoomOnMouseWheel: false,
          moveOnMouseMove: true,
          moveOnMouseWheel: false,
        },
        {
          type: "slider",
          xAxisIndex,
          start: zoomRange.value.start,
          end: zoomRange.value.end,
          height: 22,
          bottom: 8,
          brushSelect: false,
          backgroundColor: "#edf3fa",
          borderColor: "#d8e4f4",
          fillerColor: "rgba(31, 109, 255, 0.18)",
          handleSize: "85%",
          handleStyle: {
            color: "#1f6dff",
            borderColor: "#1f6dff",
          },
          moveHandleStyle: {
            color: "rgba(31, 109, 255, 0.12)",
          },
          dataBackground: {
            lineStyle: { color: "#9fb6d8" },
            areaStyle: { color: "rgba(159, 182, 216, 0.18)" },
          },
          selectedDataBackground: {
            lineStyle: { color: "#1f6dff" },
            areaStyle: { color: "rgba(31, 109, 255, 0.16)" },
          },
          labelFormatter: formatZoomLabel,
          textStyle: { color: "#60708a", fontSize: 10 },
        },
      ]
    : [];

const buildNormalizedOption = (): EChartsCoreOption => {
  const categories = props.data.categories;
  const faultMarkLine = buildFaultMarkLine(categories);
  return {
    animation: false,
    color: normalizedSeries.value.map((item) => item.color),
    tooltip: {
      trigger: "axis",
      confine: true,
      axisPointer: { type: "line", lineStyle: { color: "#9db9e8" } },
      backgroundColor: "rgba(255,255,255,0.98)",
      borderColor: "#dbe5f5",
      borderWidth: 1,
      padding: 12,
      textStyle: { color: "#17233f", fontSize: 12 },
      formatter: (items: unknown) => {
        const params = items as Array<{ dataIndex: number; axisValueLabel: string }>;
        const dataIndex = params[0]?.dataIndex ?? 0;
        const rows = normalizedSeries.value.map((item) => {
          const rawValue = item.data[dataIndex];
          const percent = normalizeValue(rawValue ?? 0, item.max);
          const marker = `<span style="display:inline-block;width:8px;height:8px;margin-right:6px;border-radius:50%;background:${item.color}"></span>`;
          return `${marker}${item.name}<b style="float:right;margin-left:18px">${formatValue(rawValue, item.unit)} / ${percent}%</b>`;
        });
        return `<strong style="display:block;margin-bottom:8px">${params[0]?.axisValueLabel ?? "--"}</strong>${rows.join("<br/>")}`;
      },
    },
    dataZoom: buildDataZoom(0),
    legend: {
      bottom: 36,
      left: 8,
      itemWidth: 10,
      itemHeight: 10,
      textStyle: { color: "#526079", fontSize: 12 },
    },
    grid: {
      left: 48,
      right: 22,
      top: 44,
      bottom: 82,
    },
    xAxis: {
      type: "category",
      boundaryGap: false,
      data: categories,
      axisLine: { lineStyle: { color: "#d8e0ee" } },
      axisTick: { show: false },
      axisLabel: {
        color: "#718096",
        fontSize: 11,
        interval: getAxisInterval(categories),
        showMinLabel: true,
        showMaxLabel: true,
      },
    },
    yAxis: {
      type: "value",
      min: 0,
      max: 100,
      interval: 25,
      axisLabel: { color: "#718096", fontSize: 11, formatter: "{value}%" },
      splitLine: { lineStyle: { color: "#edf2fa" } },
    },
    series: normalizedSeries.value.map((item, index) => ({
      name: item.name,
      type: "line",
      smooth: true,
      showSymbol: false,
      symbol: "none",
      data: item.data.map((value) => normalizeValue(value, item.max)),
      lineStyle: {
        width: item.emphasis ? 3.4 : 2.4,
        type: item.dashed ? "dashed" : "solid",
        cap: "round",
        join: "round",
      },
      markLine: index === 0 ? faultMarkLine : undefined,
    })),
  };
};

const buildRealOption = (): EChartsCoreOption => {
  const categories = props.data.categories;
  const topStart = 26;
  const gridHeight = 46;
  const gridGap = 17;
  const faultMarkLine = buildFaultMarkLine(categories);
  const series = props.data.series.filter((item) =>
    realGroups.some((group) => group.key === item.group),
  );

  return {
    animation: false,
    color: series.map((item) => item.color),
    tooltip: {
      trigger: "axis",
      confine: true,
      axisPointer: { type: "line", lineStyle: { color: "#9db9e8" } },
      backgroundColor: "rgba(255,255,255,0.98)",
      borderColor: "#dbe5f5",
      borderWidth: 1,
      padding: 12,
      textStyle: { color: "#17233f", fontSize: 12 },
      formatter: (items: unknown) => {
        const params = items as Array<{ seriesName: string; dataIndex: number; axisValueLabel: string }>;
        const dataIndex = params[0]?.dataIndex ?? 0;
        const rows = series.map((item) => {
          const rawValue = item.data[dataIndex];
          const marker = `<span style="display:inline-block;width:8px;height:8px;margin-right:6px;border-radius:50%;background:${item.color}"></span>`;
          return `${marker}${item.name}<b style="float:right;margin-left:18px">${formatValue(rawValue, item.unit)}</b>`;
        });
        return `<strong style="display:block;margin-bottom:8px">${params[0]?.axisValueLabel ?? "--"}</strong>${rows.join("<br/>")}`;
      },
    },
    axisPointer: { link: [{ xAxisIndex: "all" }] },
    dataZoom: buildDataZoom(realGroups.map((_, index) => index)),
    grid: realGroups.map((_, index) => ({
      left: 72,
      right: 22,
      top: topStart + index * (gridHeight + gridGap),
      height: gridHeight,
    })),
    xAxis: realGroups.map((_, index) => ({
      type: "category",
      gridIndex: index,
      boundaryGap: false,
      data: categories,
      axisLine: { show: index === realGroups.length - 1, lineStyle: { color: "#d8e0ee" } },
      axisTick: { show: false },
      axisLabel: {
        show: index === realGroups.length - 1,
        color: "#718096",
        fontSize: 11,
        interval: getAxisInterval(categories),
        showMinLabel: true,
        showMaxLabel: true,
      },
    })),
    yAxis: realGroups.map((group, index) => {
      const axis = getDynamicRealAxis(group);
      return {
        type: "value",
        gridIndex: index,
        name: `${group.name}\n${axis.minText}-${axis.maxText} ${group.unit}`,
        min: axis.min,
        max: axis.max,
        interval: axis.interval,
        splitNumber: 2,
        nameLocation: "middle",
        nameGap: 42,
        nameTextStyle: { color: "#17233f", fontSize: 12, fontWeight: 800, lineHeight: 18 },
        axisLabel: {
          color: "#718096",
          fontSize: 10,
          formatter: (value: number) => formatAxisValue(value, axis.precision),
        },
        splitLine: { lineStyle: { color: "#edf2fa" } },
      };
    }),
    series: series.map((item, index) => {
      const gridIndex = realGroups.findIndex((group) => group.key === item.group);
      return {
        name: item.name,
        type: "line",
        xAxisIndex: gridIndex,
        yAxisIndex: gridIndex,
        smooth: true,
        showSymbol: false,
        symbol: "none",
        data: item.data,
        lineStyle: {
          width: item.emphasis ? 3.2 : 2.2,
          type: item.dashed ? "dashed" : "solid",
          cap: "round",
          join: "round",
        },
        markLine: index === 0 ? faultMarkLine : undefined,
      };
    }),
  };
};

const renderChart = () => {
  if (!chartEl.value) return;
  if (!chart) {
    chart = init(chartEl.value);
    chart.on("datazoom", handleDataZoom);
  }
  const option = mode.value === "normalized" ? buildNormalizedOption() : buildRealOption();
  chart.setOption(option, {
    notMerge: renderedMode !== mode.value,
    lazyUpdate: true,
    replaceMerge: ["series", "legend", "xAxis", "yAxis", "grid"],
  });
  renderedMode = mode.value;
};

const resizeChart = () => chart?.resize();
const scheduleRender = () => {
  if (isPaused.value) return;
  if (renderFrame != null) return;
  renderFrame = window.requestAnimationFrame(() => {
    renderFrame = null;
    renderChart();
    resizeChart();
  });
};

watch(
  () => props.data.series.map((item) => item.key),
  (keys) => {
    const previousKnown = new Set(knownKeys.value);
    const retained = visibleKeys.value.filter((key) => keys.includes(key));
    const additions = keys.filter((key) => !previousKnown.has(key));
    visibleKeys.value = [...retained, ...additions];
    knownKeys.value = keys;
  },
  { immediate: true },
);

onMounted(() => {
  renderChart();
  window.addEventListener("resize", resizeChart);
});

watch(
  () => [
    props.data,
    props.faultCode,
    mode.value,
    visibleKeys.value,
    zoomRange.value.start,
    zoomRange.value.end,
  ],
  async () => {
    await nextTick();
    scheduleRender();
  },
  { deep: true },
);

onBeforeUnmount(() => {
  window.removeEventListener("resize", resizeChart);
  if (renderFrame != null) {
    window.cancelAnimationFrame(renderFrame);
  }
  chart?.off("datazoom", handleDataZoom);
  chart?.dispose();
});
</script>

<style scoped>
.integrated-trend-card {
  min-width: 0;
  border: 1px solid rgba(218, 226, 239, 0.92);
  border-radius: 16px;
  background: rgba(255, 255, 255, 0.95);
  box-shadow: 0 16px 38px rgba(55, 82, 128, 0.08);
  padding: 18px 18px 10px;
}

.integrated-trend-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 16px;
}

.integrated-trend-head h2 {
  margin: 0;
  color: #17233f;
  font-size: 18px;
  line-height: 1.2;
}

.integrated-trend-head p,
.axis-note {
  margin: 4px 0 0;
  color: #758198;
  font-size: 12px;
}

.integrated-toolbar {
  display: flex;
  align-items: center;
  gap: 7px;
  white-space: nowrap;
}

.integrated-toolbar button,
.integrated-toolbar span {
  min-height: 32px;
  padding: 0 13px;
  display: inline-flex;
  align-items: center;
  border: 1px solid #dce5f2;
  border-radius: 10px;
  background: #fff;
  color: #526079;
  font-size: 13px;
  font-weight: 800;
}

.integrated-toolbar button {
  cursor: pointer;
}

.integrated-toolbar .is-active {
  color: #fff;
  border-color: #1f6dff;
  background: #1f6dff;
  box-shadow: 0 10px 24px rgba(31, 109, 255, 0.18);
}

.integrated-toolbar .is-paused {
  color: #d97706;
  border-color: #fde7bd;
  background: #fff7ed;
}

.integrated-toolbar .fault-window {
  color: #d97706;
  border-color: #fde7bd;
  background: #fff7e6;
}

.integrated-toolbar .fault-window.is-active {
  color: #fff;
  border-color: #ef3d32;
  background: #ef3d32;
}

.series-picker {
  margin-top: 12px;
  display: flex;
  align-items: center;
  flex-wrap: wrap;
  gap: 8px;
}

.series-picker strong {
  color: #17233f;
  font-size: 13px;
}

.series-chip {
  min-height: 28px;
  display: inline-flex;
  align-items: center;
  gap: 6px;
  padding: 0 9px;
  border: 1px solid #dce5f2;
  border-radius: 9px;
  background: #fbfdff;
  color: #34405a;
  font-size: 12px;
  font-weight: 700;
}

.series-chip input {
  width: 13px;
  height: 13px;
  margin: 0;
  accent-color: #1f6dff;
}

.series-chip i,
.latest-strip i,
.real-legend-row i {
  width: 8px;
  height: 8px;
  border-radius: 50%;
  flex: 0 0 auto;
}

.integrated-body {
  min-width: 0;
  display: grid;
  grid-template-columns: minmax(0, 1fr);
  align-items: stretch;
}

.integrated-body.is-real {
  grid-template-columns: minmax(0, 1fr) 154px;
  gap: 12px;
}

.chart-shell {
  position: relative;
  min-width: 0;
}

.integrated-chart {
  width: 100%;
  height: 360px;
}

.chart-shell.is-real .integrated-chart {
  height: 430px;
}

.integrated-empty {
  position: absolute;
  inset: 0;
  z-index: 2;
  display: grid;
  place-items: center;
  color: #8a95ab;
  font-size: 13px;
  font-weight: 800;
  pointer-events: none;
}

.real-legend-column {
  min-width: 0;
  height: 361px;
  margin-top: 26px;
  padding-left: 12px;
  display: grid;
  grid-template-rows: repeat(6, 46px);
  row-gap: 17px;
  border-left: 1px solid #edf2fa;
}

.real-legend-row {
  min-width: 0;
  display: flex;
  align-items: center;
  justify-content: center;
  flex-wrap: wrap;
  gap: 8px 10px;
  color: #34405a;
  font-size: 12px;
  font-weight: 800;
}

.real-legend-row span {
  display: inline-flex;
  align-items: center;
  gap: 6px;
  min-width: 0;
  white-space: nowrap;
}

.latest-strip {
  display: grid;
  grid-template-columns: repeat(5, minmax(120px, 1fr));
  gap: 9px;
  padding: 0 0 2px;
}

.latest-strip span {
  min-width: 0;
  min-height: 40px;
  display: grid;
  grid-template-columns: 10px minmax(0, 1fr);
  align-items: center;
  column-gap: 7px;
  padding: 6px 10px;
  border: 1px solid #dce5f2;
  border-radius: 8px;
  background: #fbfdff;
}

.latest-strip i {
  grid-row: 1 / span 2;
}

.latest-strip b {
  min-width: 0;
  color: #64748b;
  font-size: 11px;
  line-height: 1.1;
}

.latest-strip strong {
  min-width: 0;
  color: #17233f;
  font-size: 14px;
  line-height: 1.1;
  white-space: nowrap;
}

@media (max-width: 1280px) {
  .integrated-trend-head {
    flex-direction: column;
  }

  .integrated-toolbar {
    flex-wrap: wrap;
  }

  .latest-strip {
    grid-template-columns: repeat(3, minmax(120px, 1fr));
  }
}
</style>
