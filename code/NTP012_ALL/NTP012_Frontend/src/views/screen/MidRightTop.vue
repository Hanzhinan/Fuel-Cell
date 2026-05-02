<template>
  <div ref="chartRef" class="mid-right-top"></div>
</template>

<script setup lang="ts">
// import Block from '../Block.vue';
import { ref, onMounted, onBeforeUnmount, watch, inject } from "vue";

import * as echarts from "echarts";

// 定义串口功能接口
interface SerialPortInterface {
  connectToSerialPort: () => Promise<any>;
  sendData: (data: string) => void;
  cutPort: () => Promise<void>;
  port: any;
  reader: any;
  voltageData: any;
  updateVoltageData: (value: number) => void;
  stackVoltageData: any;
  updateStackVoltageData: (value: number) => void;
  stackTempData: any;
  updateStackTempData: (value: number) => void;
  envTempData: any;
  updateEnvTempData: (value: number) => void;
  powerData: any;
  updatePowerData: (value: number) => void;
  parseSerialResponse: (data: Uint8Array) => void;
}

// 从父组件注入串口功能
const serialPort = inject<SerialPortInterface | null>("serialPort", null);

// 获取 DOM 元素的引用（用于初始化图表）
const chartRef = ref<HTMLElement | null>(null);
// 存储 ECharts 实例
let chartInstance: echarts.ECharts | null = null;

// 初始化图表的方法
const initChart = () => {
  if (chartRef.value) {
    // 初始化 echarts 实例
    chartInstance = echarts.init(chartRef.value);

    // 配置项
    const option = {
      title: {
        text: "功率实时曲线",
      },
      grid: {
        left: "3%",
        right: "4%",
        bottom: "15%", // 增加底部边距以容纳dataZoom滑块
        containLabel: true,
      },
      // 添加dataZoom组件以支持拖拽查看历史记录
      dataZoom: [
        {
          type: "inside", // 内置型dataZoom，支持鼠标滚轮缩放和拖拽
          xAxisIndex: 0, // 控制x轴
          start: 67, // 初始显示最近1/3的数据（约100个点）
          end: 100, // 初始显示数据的结束位置（百分比）
          zoomOnMouseWheel: true, // 鼠标滚轮缩放
          moveOnMouseMove: true, // 鼠标拖拽平移
          preventDefaultMouseMove: false // 不阻止默认鼠标移动事件
        },
        {
          type: "slider", // 滑动条型dataZoom
          xAxisIndex: 0, // 控制x轴
          start: 67, // 初始显示最近1/3的数据（约100个点）
          end: 100, // 初始显示数据的结束位置（百分比）
          height: 15, // 滑块高度
          bottom: 5, // 滑块位置
          backgroundColor: "rgba(0,0,0,0.1)", // 背景色
          fillerColor: "rgba(135,206,250,0.4)", // 填充色
          borderColor: "rgba(135,206,250,0.8)", // 边框色
          handleIcon: "M10.7,11.9v-1.3H9.3v1.3c-4.9,0.3-8.8,4.4-8.8,9.4c0,5,3.9,9.1,8.8,9.4v1.3h1.3v-1.3c4.9-0.3,8.8-4.4,8.8-9.4C19.5,16.3,15.6,12.2,10.7,11.9z M13.3,24.4H6.7V23h6.6V24.4z M13.3,19.6H6.7v-1.4h6.6V19.6z",
          handleSize: 10, // 手柄大小
          handleStyle: {
            color: "rgba(135,206,250,0.8)", // 手柄颜色
            shadowBlur: 3, // 阴影模糊
            shadowColor: "rgba(0,0,0,0.6)", // 阴影颜色
            shadowOffsetX: 2, // 阴影X偏移
            shadowOffsetY: 2 // 阴影Y偏移
          }
        }
      ],
      xAxis: {
        type: "category",
        boundaryGap: false,
        data: [],
      },
      yAxis: {
        type: "value",
        name: "功率(W)",
        // 初始化时不设置固定范围，由updateChart动态计算
      },
      tooltip: {
        trigger: "axis",
        formatter: function (params: any) {
          const dataPoint = params[0];
          return (
            dataPoint.name +
            "<br/>" +
            dataPoint.marker +
            dataPoint.seriesName +
            ": " +
            dataPoint.value +
            "W"
          );
        },
      },
      series: [
        {
          name: "系统功率",
          type: "line",
          smooth: true,
          symbol: "none",
          lineStyle: {
            color: "#5470C6",
            width: 5,
          },
          areaStyle: {},
          data: [],
          animation: false,
        },
      ],
    };

    // 使用配置项渲染图表
    chartInstance.setOption(option);
  }
};

// 更新图表数据
const updateChart = () => {
  if (!chartInstance || !serialPort) {
    return;
  }

  // 定义数据点类型
  interface DataPoint {
    time: string;
    value: number;
  }

  // 从powerData中提取时间和值
  const timeData = serialPort.powerData?.value?.map((item: DataPoint) => item.time) || [];
  const powerValues =
    serialPort.powerData?.value?.map((item: DataPoint) => item.value) || [];

  // 计算最大功率值
  let maxPower = 0;
  if (powerValues.length > 0) {
    maxPower = Math.max(...powerValues);
  }

  // 动态调整Y轴范围：最小值固定为0，上限为能被50整除的数值
  const yAxisMin = 0;
  // 计算能被50整除的上限值
  const yAxisMax = Math.ceil(maxPower / 50) * 50;

  // 功率曲线Y轴步进固定为50
  const yAxisInterval = 50;

  // 更新图表数据
  chartInstance.setOption({
    xAxis: {
      data: timeData,
    },
    yAxis: {
      min: yAxisMin,
      max: yAxisMax,
      interval: yAxisInterval,
    },
    series: [
      {
        data: powerValues,
      },
    ],
  });
};

// 窗口大小变化时调整图表尺寸
const resizeChart = () => {
  chartInstance?.resize();
};

// 监听功率数据变化，实时更新图表
if (serialPort && serialPort.powerData) {
  watch(
    () => serialPort.powerData.value,
    (newVal) => {
      if (newVal && newVal.length > 0) {
        updateChart();
      }
    },
    { deep: true }
  );
}

// 组件挂载后执行初始化
onMounted(() => {
  initChart();
  // 监听窗口大小变化事件以支持响应式
  window.addEventListener("resize", resizeChart);
  // 初始更新一次图表
  updateChart();
});

// 组件卸载前清理资源，防止内存泄漏
onBeforeUnmount(() => {
  window.removeEventListener("resize", resizeChart);
  chartInstance?.dispose(); // 销毁 echarts 实例
});
</script>

<style lang="scss" scoped>
.mid-right-top {
  grid-area: mid-right-top;
}
</style>
