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
        <span class="is-active">实时</span>
        <span>1分钟</span>
        <span>5分钟</span>
        <span>10分钟</span>
      </div>
    </div>
    <div ref="chartEl" class="trend-chart"></div>
  </section>
</template>

<script setup lang="ts">
import { onBeforeUnmount, onMounted, ref, watch } from "vue";
import * as echarts from "echarts";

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

const props = defineProps<{
  title: string;
  subtitle: string;
  unit: string;
  categories: string[];
  series: TrendSeries[];
  yMin?: number;
  yMax?: number;
  yInterval?: number;
  thresholds?: ThresholdLine[];
}>();

const chartEl = ref<HTMLDivElement | null>(null);
let chart: echarts.ECharts | null = null;

const renderChart = () => {
  if (!chartEl.value) return;
  if (!chart) chart = echarts.init(chartEl.value);

  const thresholdData = props.thresholds?.map((line) => ({
    yAxis: line.value,
    name: line.name,
    lineStyle: { color: line.color, type: "dashed", width: 1.5 },
    label: { show: false },
  }));

  chart.setOption({
    color: props.series.map((item) => item.color),
    tooltip: {
      trigger: "axis",
      backgroundColor: "rgba(255,255,255,0.96)",
      borderColor: "#dbe5f5",
      textStyle: { color: "#24324b" },
      valueFormatter: (value: number) => `${value} ${props.unit}`,
    },
    legend: {
      top: 0,
      right: 0,
      itemWidth: 18,
      itemHeight: 3,
      textStyle: { color: "#5a6680", fontSize: 12 },
    },
    grid: { left: 42, right: 18, top: 42, bottom: 30 },
    xAxis: {
      type: "category",
      boundaryGap: false,
      data: props.categories,
      axisLine: { lineStyle: { color: "#d8e0ee" } },
      axisTick: { show: false },
      axisLabel: { color: "#78849c", fontSize: 11 },
    },
    yAxis: {
      type: "value",
      name: props.unit,
      min: props.yMin,
      max: props.yMax,
      interval: props.yInterval,
      nameTextStyle: { color: "#78849c", padding: [0, 28, 0, 0] },
      splitLine: { lineStyle: { color: "#edf2fa" } },
      axisLabel: { color: "#78849c", fontSize: 11 },
    },
    series: props.series.map((item, index) => ({
      name: item.name,
      type: "line",
      smooth: true,
      showSymbol: true,
      symbolSize: 5,
      data: item.data,
      lineStyle: { width: 2.5 },
      markLine: index === 0 && thresholdData?.length ? { symbol: "none", data: thresholdData } : undefined,
    })),
  });
};

const resizeChart = () => chart?.resize();

onMounted(() => {
  renderChart();
  window.addEventListener("resize", resizeChart);
});

watch(
  () => [props.categories, props.series, props.thresholds, props.yMin, props.yMax, props.yInterval],
  renderChart,
  { deep: true },
);

onBeforeUnmount(() => {
  window.removeEventListener("resize", resizeChart);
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

.trend-actions span {
  padding: 4px 8px;
  border-radius: 7px;
}

.trend-actions .is-active {
  color: #1f6dff;
  background: #eaf2ff;
  font-weight: 700;
}

.trend-chart {
  width: 100%;
  height: 220px;
}

@media (max-width: 1100px) {
  .trend-actions span:not(.is-active) {
    display: none;
  }
}
</style>
