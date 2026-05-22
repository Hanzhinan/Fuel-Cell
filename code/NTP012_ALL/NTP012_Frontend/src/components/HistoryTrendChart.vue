<template>
  <section class="history-trend-card">
    <div class="history-trend-head">
      <h2>{{ data.title }}</h2>
      <span>{{ data.subtitle }}</span>
    </div>
    <div v-if="!hasHistoryData" class="history-empty">暂无历史回放数据</div>
    <div ref="chartEl" class="history-trend-chart"></div>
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
  MarkPointComponent,
  TooltipComponent,
} from "echarts/components";
import { init, use, type ECharts, type EChartsCoreOption } from "echarts/core";
import { CanvasRenderer } from "echarts/renderers";
import type { HistoryTrendData } from "../api/types";

use([
  CanvasRenderer,
  DataZoomComponent,
  GridComponent,
  LegendComponent,
  LineChart,
  MarkLineComponent,
  MarkPointComponent,
  TooltipComponent,
]);

const colors = ["#1f6dff", "#7c3aed", "#06b6d4", "#14b8a6", "#16a34a", "#f59e0b"];

const props = defineProps<{
  data: HistoryTrendData;
}>();

const chartEl = ref<HTMLDivElement | null>(null);
let chart: ECharts | null = null;
const zoomRange = ref({ start: 0, end: 100 });
const zoomTouched = ref(false);

const hasHistoryData = computed(() => props.data.series.some((item) => item.data.length > 0));

const getDefaultZoomStart = (pointCount: number): number => {
  if (pointCount > 1200) return 80;
  if (pointCount > 600) return 70;
  if (pointCount > 300) return 60;
  return 0;
};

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
  zoomTouched.value = true;
};

const renderChart = () => {
  if (!chartEl.value) return;
  if (!chart) {
    chart = init(chartEl.value);
    chart.on("datazoom", handleDataZoom);
  }
  const categories = props.data.categories;
  const series = props.data.series;
  const symbolVisible = categories.length <= 300;
  const markerPointData = props.data.markers
    .map((marker) => {
      const dataIndex = categories.indexOf(marker.xAxis);
      if (dataIndex < 0) return null;
      return {
        coord: [marker.xAxis, series[0]?.data[dataIndex] ?? 0],
        name: marker.name,
      };
    })
    .filter((item): item is { coord: Array<string | number>; name: string } => item != null);

  const option: EChartsCoreOption = {
    color: colors,
    animation: false,
    tooltip: {
      trigger: "axis",
      confine: true,
      axisPointer: { type: "line", lineStyle: { color: "#b8cdf2", type: "dashed" } },
      backgroundColor: "rgba(255,255,255,0.98)",
      borderColor: "#dbe5f5",
      borderWidth: 1,
      padding: 12,
      textStyle: { color: "#17233f", fontSize: 12 },
      formatter: (items: unknown) => {
        const params = items as Array<{ axisValueLabel: string; dataIndex: number }>;
        const dataIndex = params[0]?.dataIndex ?? 12;
        const rows = series.map((item, index) => {
          const value = item.data[dataIndex] ?? "--";
          const marker = `<span style="display:inline-block;width:8px;height:8px;margin-right:6px;border-radius:50%;background:${colors[index]}"></span>`;
          return `${marker}${item.name}<b style="float:right;margin-left:18px">${value} ${item.unit}</b>`;
        });
        const faultText = props.data.markers.find(
          (marker) => marker.xAxis === categories[dataIndex],
        )?.name;
        const faultRow = faultText
          ? `<div style="margin-top:8px;color:#ef3d32;font-weight:800">${faultText}</div>`
          : "";
        return `<strong style="display:block;margin-bottom:8px">${categories[dataIndex] ?? "--"}</strong>${rows.join("<br/>")}${faultRow}`;
      },
    },
    axisPointer: { link: [{ xAxisIndex: "all" }] },
    dataZoom: hasHistoryData.value
      ? [
          {
            type: "inside",
            xAxisIndex: [0, 1, 2, 3],
            start: zoomRange.value.start,
            end: zoomRange.value.end,
            zoomOnMouseWheel: true,
            moveOnMouseMove: true,
            moveOnMouseWheel: true,
          },
          {
            type: "slider",
            xAxisIndex: [0, 1, 2, 3],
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
            textStyle: { color: "#60708a", fontSize: 10 },
          },
        ]
      : [],
    legend: {
      top: 2,
      right: 6,
      itemWidth: 16,
      itemHeight: 3,
      textStyle: { color: "#526079", fontSize: 12 },
    },
    grid: [
      { left: 118, right: 24, top: 40, height: 48 },
      { left: 118, right: 24, top: 102, height: 40 },
      { left: 118, right: 24, top: 156, height: 40 },
      { left: 118, right: 24, top: 210, height: 40 },
    ],
    xAxis: [0, 1, 2, 3].map((gridIndex) => ({
      type: "category",
      gridIndex,
      boundaryGap: false,
      data: categories,
      axisLine: { show: gridIndex === 3, lineStyle: { color: "#d8e0ee" } },
      axisTick: { show: false },
      axisLabel: { show: gridIndex === 3, color: "#718096", fontSize: 11 },
    })),
    yAxis: props.data.yAxes.map((axis, gridIndex) => ({
      ...axis,
      type: "value",
      gridIndex,
      nameLocation: "middle",
      nameGap: 72,
      nameTextStyle: { color: "#526079", fontWeight: 700, fontSize: 12 },
      splitLine: { lineStyle: { color: "#edf2fa" } },
      axisLabel: { color: "#718096", fontSize: 11 },
    })),
    series: series.map((item, index) => ({
      name: item.name,
      type: "line",
      xAxisIndex: item.grid,
      yAxisIndex: item.grid,
      data: item.data,
      smooth: true,
      showSymbol: symbolVisible,
      symbolSize: 4,
      sampling: categories.length > 600 ? "lttb" : undefined,
      lineStyle: { width: 2.2 },
      markPoint: index === 0 && markerPointData.length ? { symbol: "circle", symbolSize: 10, itemStyle: { color: "#ef3d32" }, data: markerPointData } : undefined,
    })),
  };

  chart.setOption(option);
};

const resizeChart = () => chart?.resize();

onMounted(() => {
  renderChart();
  window.addEventListener("resize", resizeChart);
});

watch(
  () => [
    props.data.categories.length,
    props.data.categories[0],
    props.data.categories[props.data.categories.length - 1],
  ],
  () => {
    if (!zoomTouched.value) {
      zoomRange.value = {
        start: getDefaultZoomStart(props.data.categories.length),
        end: 100,
      };
    }
    renderChart();
  },
  { immediate: true },
);

watch(
  () => props.data,
  () => {
    renderChart();
  },
  { deep: true },
);

onBeforeUnmount(() => {
  window.removeEventListener("resize", resizeChart);
  chart?.off("datazoom", handleDataZoom);
  chart?.dispose();
});
</script>

<style scoped>
.history-trend-card {
  min-width: 0;
  min-height: 314px;
  border: 1px solid rgba(218, 226, 239, 0.9);
  border-radius: 16px;
  background: rgba(255, 255, 255, 0.94);
  box-shadow: 0 14px 36px rgba(55, 82, 128, 0.08);
  padding: 14px 16px 10px;
}

.history-trend-head {
  display: flex;
  align-items: baseline;
  gap: 14px;
}

.history-trend-head h2 {
  margin: 0;
  color: #17233f;
  font-size: 16px;
}

.history-trend-head span {
  color: #7f8aa3;
  font-size: 12px;
}

.history-trend-chart {
  width: 100%;
  height: 276px;
}

.history-empty {
  color: #8a95ab;
  font-size: 13px;
  font-weight: 700;
  padding: 12px 4px 0;
}
</style>
