<template>
  <section class="trend-card">
    <div class="trend-head">
      <div>
        <p class="trend-title">{{ title }}</p>
        <span class="trend-subtitle">{{ subtitle }}</span>
        <div v-if="props.thresholds?.length" class="threshold-chips">
          <span v-for="line in props.thresholds" :key="line.name" :style="{ color: line.color }">
            <i :style="{ backgroundColor: line.color }"></i>{{ line.name }} {{ line.value }}{{ props.unit }}
          </span>
        </div>
      </div>
      <div class="trend-actions" aria-label="chart time range">
        <button
          v-if="props.showPauseControl"
          type="button"
          :class="{ 'is-paused': isPaused }"
          @click="togglePause"
        >
          {{ isPaused ? "恢复" : "暂停" }}
        </button>
        <button
          v-for="item in enabledRangeOptions"
          :key="item.key"
          type="button"
          :class="{ 'is-active': activeRange === item.key }"
          @click="setActiveRange(item.key)"
        >
          {{ item.label }}
        </button>
      </div>
    </div>
    <div ref="chartEl" class="trend-chart"></div>
  </section>
</template>

<script setup lang="ts">
import { computed, onBeforeUnmount, onMounted, ref, watch } from "vue";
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

use([CanvasRenderer, DataZoomComponent, GridComponent, LegendComponent, LineChart, MarkLineComponent, TooltipComponent]);

interface TrendSeries {
  name: string;
  color: string;
  data: number[];
}

interface ThresholdLine {
  name: string;
  value: number;
  color: string;
}

type TrendRangeKey = "live" | "1m" | "5m" | "10m";

const props = defineProps<{
  title: string;
  subtitle: string;
  unit: string;
  categories: string[];
  timestamps?: number[];
  series: TrendSeries[];
  yMin?: number;
  yMax?: number;
  yInterval?: number;
  thresholds?: ThresholdLine[];
  rangeKeys?: TrendRangeKey[];
  showDataZoom?: boolean;
  showPauseControl?: boolean;
  dynamicYAxis?: boolean;
  dynamicYAxisLowerPadding?: number;
  dynamicYAxisUpperPadding?: number;
  dynamicYAxisPreferZeroFloor?: boolean;
  dynamicYAxisMinFloor?: number;
}>();

const chartEl = ref<HTMLDivElement | null>(null);
const activeRange = ref<TrendRangeKey>("live");
const isPaused = ref(false);
let chart: ECharts | null = null;
let renderFrame: number | null = null;
let resizeObserver: ResizeObserver | null = null;
const zoomRange = ref({ start: 0, end: 100 });
const zoomTouched = ref(false);
const allRangeOptions: Array<{ key: TrendRangeKey; label: string; windowMs: number }> = [
  { key: "live", label: "实时", windowMs: 30_000 },
  { key: "1m", label: "1分钟", windowMs: 60_000 },
  { key: "5m", label: "5分钟", windowMs: 5 * 60_000 },
  { key: "10m", label: "10分钟", windowMs: 10 * 60_000 },
];

const enabledRangeOptions = computed(() => {
  if (!props.rangeKeys?.length) return allRangeOptions;
  return allRangeOptions.filter((item) => props.rangeKeys?.includes(item.key));
});

const formatAxisTimeLabel = (value: number): string => {
  const date = new Date(value);
  const pad = (item: number) => item.toString().padStart(2, "0");
  return `${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`;
};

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

const buildFallbackCategories = (): string[] => {
  const now = Date.now();
  const stepMs = 12_000;
  return Array.from({ length: 6 }, (_, index) =>
    formatAxisTimeLabel(now - stepMs * (5 - index)),
  );
};

const currentRangeWindowMs = computed(() =>
  enabledRangeOptions.value.find((item) => item.key === activeRange.value)?.windowMs ?? 30_000,
);

const displayedCategories = computed(() =>
  props.categories.length ? props.categories : buildFallbackCategories(),
);

const displayedSeries = computed(() => {
  return props.series.map((item) => ({
    ...item,
    data: displayedCategories.value.map((_, index) => item.data[index] ?? 0),
  }));
});

const getLatestWindowZoomRange = (): { start: number; end: number } => {
  const totalCount = displayedCategories.value.length;
  if (totalCount <= 1) return { start: 0, end: 100 };

  const lastIndex = totalCount - 1;
  const timestamps = props.timestamps ?? [];
  if (timestamps.length === totalCount) {
    const latestTimestamp = timestamps[lastIndex] ?? 0;
    const cutoffTimestamp = latestTimestamp - currentRangeWindowMs.value;
    const startIndex = timestamps.findIndex((timestamp) => timestamp >= cutoffTimestamp);
    const safeStartIndex = startIndex >= 0 ? startIndex : lastIndex;
    return {
      start: Number(((safeStartIndex / lastIndex) * 100).toFixed(2)),
      end: 100,
    };
  }

  return { start: 0, end: 100 };
};

const formatZoomLabel = (value: number | string, valueText?: string): string => {
  const categories = displayedCategories.value;
  const timestamps = props.timestamps ?? [];
  const numericIndex = typeof value === "number" ? Math.round(value) : categories.indexOf(String(value));
  if (numericIndex < 0 || numericIndex >= categories.length) return valueText ?? String(value);

  if (timestamps.length === categories.length) {
    const startTimestamp = timestamps[0] ?? 0;
    const currentTimestamp = timestamps[numericIndex] ?? startTimestamp;
    return numericIndex === 0 ? "0s" : formatElapsedDuration(currentTimestamp - startTimestamp);
  }

  return numericIndex === 0 ? "0" : `${numericIndex}`;
};

const applyActiveRangeZoom = (): void => {
  if (zoomTouched.value) return;
  zoomRange.value = getLatestWindowZoomRange();
};

const setActiveRange = (key: TrendRangeKey): void => {
  activeRange.value = key;
  zoomTouched.value = false;
  applyActiveRangeZoom();
  scheduleRender();
};

const getZoomedIndices = (length: number): number[] => {
  if (length <= 0) return [];
  const lastIndex = length - 1;
  const startIndex = Math.max(0, Math.floor((zoomRange.value.start / 100) * lastIndex));
  const endIndex = Math.min(lastIndex, Math.ceil((zoomRange.value.end / 100) * lastIndex));
  if (endIndex < startIndex) return [startIndex];
  return Array.from({ length: endIndex - startIndex + 1 }, (_, index) => startIndex + index);
};

const zoomedDisplayedSeries = computed(() => {
  const indices = getZoomedIndices(displayedCategories.value.length);
  return displayedSeries.value.map((item) => ({
    ...item,
    data: indices.map((index) => item.data[index] ?? 0),
  }));
});

const getAxisStep = (range: number): number => {
  if (range <= 3) return 0.5;
  if (range <= 8) return 1;
  if (range <= 16) return 2;
  if (range <= 35) return 5;
  if (range <= 80) return 10;
  if (range <= 200) return 20;
  return 50;
};

const roundAxisValue = (
  value: number,
  step: number,
  direction: "down" | "up",
): number => {
  const ratio = value / step;
  const rounded = direction === "down" ? Math.floor(ratio) : Math.ceil(ratio);
  return Number((rounded * step).toFixed(2));
};

const resolvedYAxis = computed(() => {
  if (!props.dynamicYAxis) {
    return {
      min: props.yMin,
      max: props.yMax,
      interval: props.yInterval,
    };
  }

  const values = zoomedDisplayedSeries.value
    .flatMap((series) => series.data)
    .filter((value) => Number.isFinite(value));
  if (!values.length) {
    return {
      min: props.yMin,
      max: props.yMax,
      interval: props.yInterval,
    };
  }

  const minValue = Math.min(...values);
  const maxValue = Math.max(...values);
  const lowerPadding = props.dynamicYAxisLowerPadding ?? 2;
  const upperPadding = props.dynamicYAxisUpperPadding ?? 3;
  const minFloor = Number.isFinite(props.dynamicYAxisMinFloor)
    ? props.dynamicYAxisMinFloor
    : undefined;
  let axisMin = minValue - lowerPadding;
  let axisMax = maxValue + upperPadding;

  if ((props.dynamicYAxisPreferZeroFloor ?? true) && minValue >= 0) {
    axisMin = Math.max(0, axisMin);
  }
  if (minFloor !== undefined) {
    axisMin = Math.max(minFloor, axisMin);
  }

  const axisStep = getAxisStep(axisMax - axisMin);
  axisMin = roundAxisValue(axisMin, axisStep, "down");
  axisMax = roundAxisValue(axisMax, axisStep, "up");
  if (minFloor !== undefined) {
    axisMin = Math.max(minFloor, axisMin);
  }

  if (axisMax <= axisMin) {
    axisMax = Number((axisMin + axisStep).toFixed(2));
  }

  return {
    min: axisMin,
    max: axisMax,
    interval: axisStep,
  };
});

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
  zoomTouched.value = true;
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

const renderChart = () => {
  if (!chartEl.value) return;
  if (!chart) {
    chart = init(chartEl.value);
    chart.on("datazoom", handleDataZoom);
  }
  const axisCategories = displayedCategories.value;
  const visibleLabelCount = 6;
  const xAxisInterval =
    axisCategories.length > visibleLabelCount
      ? Math.ceil(axisCategories.length / visibleLabelCount) - 1
      : 0;

  const thresholdData = props.thresholds?.map((line) => ({
    yAxis: line.value,
    name: line.name,
    lineStyle: { color: line.color, type: "dashed", width: 1.5 },
    label: { show: false },
  }));

  const option: EChartsCoreOption = {
    animation: false,
    color: displayedSeries.value.map((item) => item.color),
    tooltip: {
      trigger: "axis",
      backgroundColor: "rgba(255,255,255,0.96)",
      borderColor: "#dbe5f5",
      textStyle: { color: "#24324b" },
      valueFormatter: (value: number) => `${value} ${props.unit}`,
    },
    dataZoom:
      props.showDataZoom && axisCategories.length > 1
        ? [
            {
              type: "inside",
              xAxisIndex: 0,
              start: zoomRange.value.start,
              end: zoomRange.value.end,
              zoomOnMouseWheel: false,
              moveOnMouseMove: true,
              moveOnMouseWheel: false,
            },
            {
              type: "slider",
              xAxisIndex: 0,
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
        : [],
    legend: {
      top: 0,
      right: 0,
      itemWidth: 18,
      itemHeight: 3,
      textStyle: { color: "#5a6680", fontSize: 12 },
    },
    grid: {
      left: 34,
      right: 14,
      top: 42,
      bottom: props.showDataZoom ? 58 : 30,
    },
    xAxis: {
      type: "category",
      boundaryGap: false,
      data: axisCategories,
      axisLine: { lineStyle: { color: "#d8e0ee" } },
      axisTick: { show: false },
      axisLabel: {
        color: "#78849c",
        fontSize: 11,
        interval: xAxisInterval,
        hideOverlap: false,
        showMinLabel: true,
        showMaxLabel: true,
        margin: 8,
      },
    },
    yAxis: {
      type: "value",
      name: props.unit,
      min: resolvedYAxis.value.min,
      max: resolvedYAxis.value.max,
      interval: resolvedYAxis.value.interval,
      nameGap: 10,
      nameTextStyle: { color: "#78849c", padding: [0, 0, 4, 0] },
      splitLine: { lineStyle: { color: "#edf2fa" } },
      axisLabel: { color: "#78849c", fontSize: 11, margin: 8 },
    },
    series: displayedSeries.value.map((item, index) => ({
      name: item.name,
      type: "line",
      smooth: true,
      showSymbol: false,
      symbol: "none",
      data: item.data,
      lineStyle: { width: 2.5, cap: "round", join: "round" },
      markLine: index === 0 && thresholdData?.length ? { symbol: "none", data: thresholdData } : undefined,
    })),
  };
  chart.setOption(option, false, true);
};

const resizeChart = () => chart?.resize();
const scheduleRender = () => {
  if (isPaused.value) return;
  if (renderFrame != null) return;
  renderFrame = window.requestAnimationFrame(() => {
    renderFrame = null;
    renderChart();
  });
};

onMounted(() => {
  applyActiveRangeZoom();
  renderChart();
  if (chartEl.value) {
    resizeObserver = new ResizeObserver(() => {
      resizeChart();
    });
    resizeObserver.observe(chartEl.value);
  }
  window.addEventListener("resize", resizeChart);
});

watch(
  () => [
    props.categories,
    props.timestamps,
    props.series,
    props.thresholds,
    props.yMin,
    props.yMax,
    props.yInterval,
    props.dynamicYAxis,
    props.dynamicYAxisLowerPadding,
    props.dynamicYAxisUpperPadding,
    props.dynamicYAxisPreferZeroFloor,
    props.dynamicYAxisMinFloor,
    props.rangeKeys,
    props.showDataZoom,
    activeRange.value,
    zoomRange.value.start,
    zoomRange.value.end,
  ],
  scheduleRender,
  { deep: true },
);

watch(
  () => [
    props.categories.length,
    props.categories[0],
    props.categories[props.categories.length - 1],
    props.timestamps?.[0],
    props.timestamps?.[props.timestamps.length - 1],
    activeRange.value,
  ],
  () => {
    applyActiveRangeZoom();
    scheduleRender();
  },
  { immediate: true },
);

watch(
  enabledRangeOptions,
  (options) => {
    if (options.some((item) => item.key === activeRange.value)) return;
    setActiveRange(options[0]?.key ?? "live");
  },
  { immediate: true },
);

onBeforeUnmount(() => {
  window.removeEventListener("resize", resizeChart);
  resizeObserver?.disconnect();
  resizeObserver = null;
  if (renderFrame != null) {
    window.cancelAnimationFrame(renderFrame);
  }
  chart?.off("datazoom", handleDataZoom);
  chart?.dispose();
});
</script>

<style scoped>
.trend-card {
  min-width: 0;
  border: 1px solid rgba(218, 226, 239, 0.9);
  border-radius: 16px;
  background: rgba(255, 255, 255, 0.92);
  box-shadow: 0 14px 36px rgba(55, 82, 128, 0.08);
  padding: 16px 16px 10px;
}

.trend-head {
  display: flex;
  align-items: flex-start;
  justify-content: space-between;
  gap: 12px;
}

.trend-title {
  margin: 0;
  color: #17233f;
  font-size: 15px;
  font-weight: 700;
}

.trend-subtitle {
  display: inline-block;
  margin-top: 4px;
  color: #7f8aa3;
  font-size: 12px;
}

.threshold-chips {
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
  margin-top: 8px;
  font-size: 12px;
  font-weight: 700;
}

.threshold-chips span {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  padding: 4px 8px;
  border-radius: 999px;
  background: #f8fbff;
}

.threshold-chips i {
  width: 16px;
  height: 2px;
  border-radius: 999px;
}

.trend-actions {
  display: flex;
  align-items: center;
  gap: 4px;
  padding: 3px;
  border: 1px solid #e4ebf7;
  border-radius: 9px;
  background: #f8fbff;
  color: #748098;
  font-size: 12px;
  white-space: nowrap;
}

.trend-actions button {
  padding: 4px 8px;
  border-radius: 7px;
  border: 0;
  background: transparent;
  color: inherit;
  font: inherit;
  cursor: pointer;
}

.trend-actions .is-active {
  color: #1f6dff;
  background: #eaf2ff;
  font-weight: 700;
}

.trend-actions .is-paused {
  color: #d97706;
  background: #fff7ed;
  font-weight: 800;
}

.trend-chart {
  width: 100%;
  height: 228px;
}

@media (max-width: 1100px) {
  .trend-actions button:not(.is-active) {
    display: none;
  }
}
</style>
