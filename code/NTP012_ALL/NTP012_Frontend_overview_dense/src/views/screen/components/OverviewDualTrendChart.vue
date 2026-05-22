<template>
  <div ref="chartEl" class="overview-dual-trend-chart"></div>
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
import type { TrendChartData } from "../../../api/types";

use([CanvasRenderer, DataZoomComponent, GridComponent, LegendComponent, LineChart, MarkLineComponent, TooltipComponent]);

type RangeKey = "live" | "5m";

const props = defineProps<{
  voltageChart: TrendChartData;
  currentChart: TrendChartData;
}>();

const chartEl = ref<HTMLDivElement | null>(null);
const activeRange = ref<RangeKey>("live");
const zoomRange = ref({ start: 0, end: 100 });
let chart: ECharts | null = null;
let renderFrame: number | null = null;

const rangeOptions: Array<{ key: RangeKey; label: string; windowMs: number }> = [
  { key: "live", label: "实时", windowMs: 30_000 },
  { key: "5m", label: "5分钟", windowMs: 5 * 60_000 },
];

const formatAxisTimeLabel = (value: number): string => {
  const date = new Date(value);
  const pad = (item: number) => item.toString().padStart(2, "0");
  return `${pad(date.getHours())}:${pad(date.getMinutes())}:${pad(date.getSeconds())}`;
};

const buildFallbackCategories = (): string[] => {
  const now = Date.now();
  const stepMs = 12_000;
  return Array.from({ length: 6 }, (_, index) =>
    formatAxisTimeLabel(now - stepMs * (5 - index)),
  );
};

const sourceCategories = computed(() =>
  props.voltageChart.categories.length ? props.voltageChart.categories : buildFallbackCategories(),
);

const displayedIndices = computed(() => {
  if (
    !props.voltageChart.timestamps?.length ||
    props.voltageChart.timestamps.length !== sourceCategories.value.length
  ) {
    return sourceCategories.value.map((_, index) => index);
  }

  const option = rangeOptions.find((item) => item.key === activeRange.value) ?? rangeOptions[0]!;
  const latest = props.voltageChart.timestamps[props.voltageChart.timestamps.length - 1] ?? 0;
  const cutoff = latest - option.windowMs;
  const indices = props.voltageChart.timestamps
    .map((timestamp, index) => ({ timestamp, index }))
    .filter((item) => item.timestamp >= cutoff)
    .map((item) => item.index);

  return indices.length ? indices : [sourceCategories.value.length - 1];
});

const displayedCategories = computed(() =>
  displayedIndices.value.map((index) => sourceCategories.value[index] ?? ""),
);

const takeDisplayedData = (data: number[]) =>
  displayedIndices.value.map((index) => data[index] ?? 0);

const buildDynamicAxisRange = (chartData: TrendChartData, padding: number) => {
  const latestValues = chartData.series
    .map((item) => {
      const latestIndex = displayedIndices.value[displayedIndices.value.length - 1] ?? -1;
      return item.data[latestIndex];
    })
    .filter((value): value is number => typeof value === "number" && Number.isFinite(value));

  if (!latestValues.length) {
    return {
      min: 0,
      max: padding * 2,
      interval: 1,
    };
  }

  const effectiveValues = latestValues.filter((value) => Math.abs(value) > 0.001);
  const centerValue = Math.round(effectiveValues[0] ?? latestValues[0] ?? 0);
  const min = Math.max(0, centerValue - padding);
  const max = centerValue + padding;

  return {
    min,
    max: max > min ? max : min + padding * 2,
    interval: 1,
  };
};

const buildMarkLineData = (chartData: TrendChartData) =>
  chartData.thresholds?.map((line) => ({
    yAxis: line.value,
    name: line.name,
    lineStyle: { color: line.color, type: "dashed", width: 1.4 },
    label: { show: false },
  })) ?? [];

const handleDataZoom = (event: unknown) => {
  const payload = event as {
    start?: number;
    end?: number;
    batch?: Array<{ start?: number; end?: number }>;
  };
  const range = payload.batch?.[0] ?? payload;
  if (typeof range.start !== "number" || typeof range.end !== "number") return;
  zoomRange.value = {
    start: Number(range.start.toFixed(2)),
    end: Number(range.end.toFixed(2)),
  };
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

  const voltageMarkLines = buildMarkLineData(props.voltageChart);
  const currentMarkLines = buildMarkLineData(props.currentChart);
  const voltageAxisRange = buildDynamicAxisRange(props.voltageChart, 3);
  const currentAxisRange = buildDynamicAxisRange(props.currentChart, 2);

  const option: EChartsCoreOption = {
    animation: false,
    color: [
      ...props.voltageChart.series.map((item) => item.color),
      ...props.currentChart.series.map((item) => item.color),
    ],
    tooltip: {
      trigger: "axis",
      backgroundColor: "rgba(255,255,255,0.96)",
      borderColor: "#dbe5f5",
      textStyle: { color: "#24324b" },
    },
    legend: {
      top: 0,
      right: 0,
      itemWidth: 8,
      itemHeight: 8,
      textStyle: { color: "#5a6680", fontSize: 11 },
      data: [
        ...props.voltageChart.series.map((item) => item.name),
        ...props.currentChart.series.map((item) => item.name),
      ],
    },
    grid: [
      { left: 42, right: 14, top: 34, height: "30%" },
      { left: 42, right: 14, top: "58%", height: "21%" },
    ],
    xAxis: [
      {
        type: "category",
        boundaryGap: false,
        gridIndex: 0,
        data: axisCategories,
        axisLine: { show: false },
        axisTick: { show: false },
        axisLabel: { show: false },
      },
      {
        type: "category",
        boundaryGap: false,
        gridIndex: 1,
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
    ],
    yAxis: [
      {
        type: "value",
        gridIndex: 0,
        name: props.voltageChart.unit,
        min: voltageAxisRange.min,
        max: voltageAxisRange.max,
        interval: voltageAxisRange.interval,
        nameGap: 12,
        nameTextStyle: { color: "#78849c", align: "right", padding: [0, 4, 4, 0] },
        splitLine: { lineStyle: { color: "#edf2fa" } },
        axisLabel: { color: "#78849c", fontSize: 11, margin: 8 },
      },
      {
        type: "value",
        gridIndex: 1,
        name: props.currentChart.unit,
        min: currentAxisRange.min,
        max: currentAxisRange.max,
        interval: currentAxisRange.interval,
        nameGap: 12,
        nameTextStyle: { color: "#78849c", align: "right", padding: [0, 4, 4, 0] },
        splitLine: { lineStyle: { color: "#edf2fa" } },
        axisLabel: { color: "#78849c", fontSize: 11, margin: 8 },
      },
    ],
    dataZoom: [
      {
        type: "inside",
        xAxisIndex: [0, 1],
        start: zoomRange.value.start,
        end: zoomRange.value.end,
        zoomOnMouseWheel: true,
        moveOnMouseMove: true,
        moveOnMouseWheel: true,
      },
      {
        type: "slider",
        xAxisIndex: [0, 1],
        start: zoomRange.value.start,
        end: zoomRange.value.end,
        height: 18,
        bottom: 0,
        brushSelect: false,
        backgroundColor: "#edf3fa",
        borderColor: "#d8e4f4",
        fillerColor: "rgba(31, 109, 255, 0.18)",
        handleSize: "85%",
        handleStyle: { color: "#1f6dff", borderColor: "#1f6dff" },
        textStyle: { color: "#60708a", fontSize: 10 },
      },
    ],
    series: [
      ...props.voltageChart.series.map((item, index) => ({
        name: item.name,
        type: "line",
        smooth: true,
        showSymbol: true,
        symbolSize: 4,
        xAxisIndex: 0,
        yAxisIndex: 0,
        data: takeDisplayedData(item.data),
        lineStyle: { width: 2.5 },
        markLine: index === 0 && voltageMarkLines.length
          ? { symbol: "none", data: voltageMarkLines }
          : undefined,
      })),
      ...props.currentChart.series.map((item, index) => ({
        name: item.name,
        type: "line",
        smooth: true,
        showSymbol: true,
        symbolSize: 4,
        xAxisIndex: 1,
        yAxisIndex: 1,
        data: takeDisplayedData(item.data),
        lineStyle: { width: 2.5 },
        markLine: index === 0 && currentMarkLines.length
          ? { symbol: "none", data: currentMarkLines }
          : undefined,
      })),
    ],
  };

  chart.setOption(option, false, true);
};

const resizeChart = () => chart?.resize();

const scheduleRender = () => {
  if (renderFrame != null) return;
  renderFrame = window.requestAnimationFrame(() => {
    renderFrame = null;
    renderChart();
  });
};

onMounted(() => {
  renderChart();
  window.addEventListener("resize", resizeChart);
});

watch(
  () => [
    props.voltageChart.categories,
    props.voltageChart.series,
    props.voltageChart.thresholds,
    props.currentChart.categories,
    props.currentChart.series,
    props.currentChart.thresholds,
    activeRange.value,
  ],
  scheduleRender,
  { deep: true },
);

onBeforeUnmount(() => {
  window.removeEventListener("resize", resizeChart);
  if (renderFrame != null) window.cancelAnimationFrame(renderFrame);
  chart?.off("datazoom", handleDataZoom);
  chart?.dispose();
});
</script>

<style scoped>
.overview-dual-trend-chart {
  width: 100%;
  height: 100%;
  min-height: 0;
}
</style>
