<template>
  <section class="history-trend-card">
    <div class="history-trend-head">
      <h2>历史趋势回放</h2>
      <span>故障冻结前后关键量</span>
    </div>
    <div ref="chartEl" class="history-trend-chart"></div>
  </section>
</template>

<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref } from "vue";
import * as echarts from "echarts";

const categories = ["10:20", "10:20:20", "10:20:40", "10:21", "10:21:20", "10:21:40", "10:22", "10:22:20", "10:22:40", "10:23", "10:23:20", "10:23:40", "10:24", "10:24:20", "10:24:40", "10:25", "10:25:20", "10:25:40", "10:26"];
const colors = ["#1f6dff", "#7c3aed", "#06b6d4", "#14b8a6", "#16a34a", "#f59e0b"];

const chartEl = ref<HTMLDivElement | null>(null);
let chart: echarts.ECharts | null = null;

const markerLine = [
  { xAxis: "10:21", name: "开机", label: { formatter: "开机", color: "#13945e", backgroundColor: "#eafaf1" } },
  { xAxis: "10:21:20", name: "吹扫完成", label: { formatter: "吹扫完成", color: "#13945e", backgroundColor: "#eafaf1" } },
  { xAxis: "10:23", name: "DCDC启动", label: { formatter: "DCDC启动", color: "#7c3aed", backgroundColor: "#f1edff" } },
  { xAxis: "10:24", name: "故障012", label: { formatter: "故障012", color: "#ef3d32", backgroundColor: "#ffe8e5" } },
  { xAxis: "10:25:20", name: "复位", label: { formatter: "复位", color: "#1f6dff", backgroundColor: "#eef5ff" } },
];

const series = [
  { name: "电堆电压", unit: "V", grid: 0, data: [2, 5, 8, 42, 56, 44, 43, 49, 55, 57, 58, 60, 57.8, 33, 28, 30, 26, 18, 6] },
  { name: "DCDC输出电压", unit: "V", grid: 0, data: [0, 0, 1, 5, 8, 7, 8, 10, 14, 24, 42, 41, 54.2, 18, 8, 6, 5, 3, 0] },
  { name: "电堆电流", unit: "A", grid: 1, data: [0, 1, 4, 14, 7, 10, 4, 3, 2, 3, 5, 8, 3.2, 1, 1, 4, 1, 0, 0] },
  { name: "DCDC输出电流", unit: "A", grid: 1, data: [0, 0, 0, 1, 2, 2, 1, 1, 1, 2, 3, 4, 3.1, 1, 0, 0, 0, 0, 0] },
  { name: "电堆温度", unit: "°C", grid: 2, data: [28, 29, 30, 31, 32, 32, 32, 33, 34, 35, 36, 37, 31.4, 36, 35, 34, 33, 32, 31] },
  { name: "供氢压力", unit: "kPa", grid: 3, data: [118, 122, 130, 150, 152, 152, 150, 148, 150, 160, 178, 180, 120.5, 150, 130, 122, 118, 114, 110] },
];

const renderChart = () => {
  if (!chartEl.value) return;
  if (!chart) chart = echarts.init(chartEl.value);

  chart.setOption({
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
        return `<strong style="display:block;margin-bottom:8px">${categories[dataIndex] ?? "10:24"}</strong>${rows.join("<br/>")}<div style="margin-top:8px;color:#ef3d32;font-weight:800">错误码 012 → 电压过压</div>`;
      },
    },
    axisPointer: { link: [{ xAxisIndex: "all" }] },
    legend: {
      top: 2,
      right: 6,
      itemWidth: 16,
      itemHeight: 3,
      textStyle: { color: "#526079", fontSize: 12 },
    },
    grid: [
      { left: 118, right: 24, top: 40, height: 52 },
      { left: 118, right: 24, top: 108, height: 42 },
      { left: 118, right: 24, top: 168, height: 42 },
      { left: 118, right: 24, top: 226, height: 42 },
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
    yAxis: [
      { name: "电压(V)", min: 0, max: 80, interval: 40 },
      { name: "电流(A)", min: 0, max: 20, interval: 10 },
      { name: "温度(°C)", min: 0, max: 80, interval: 40 },
      { name: "压力(kPa)", min: 0, max: 300, interval: 150 },
    ].map((axis, gridIndex) => ({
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
      showSymbol: true,
      symbolSize: 4,
      lineStyle: { width: 2.2 },
      markLine: index === 0 ? { symbol: "none", label: { padding: [4, 8], borderRadius: 7, fontWeight: 800 }, lineStyle: { color: "#c9dcfb", type: "dashed" }, data: markerLine } : undefined,
      markPoint: index === 0 ? { symbol: "circle", symbolSize: 10, itemStyle: { color: "#ef3d32" }, data: [{ coord: ["10:24", 57.8], name: "故障012" }] } : undefined,
    })),
  });
};

const resizeChart = () => chart?.resize();

onMounted(() => {
  renderChart();
  window.addEventListener("resize", resizeChart);
});

onBeforeUnmount(() => {
  window.removeEventListener("resize", resizeChart);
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
</style>
