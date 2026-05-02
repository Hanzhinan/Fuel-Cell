<template>
  <div ref="chartRef" class="mid-center-bottom"></div>
</template>

<script setup lang="ts">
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
  deviceData: any;
  parseSerialResponse: (data: Uint8Array) => void;
}

// 从父组件注入串口功能和电流数据
const serialPort = inject<SerialPortInterface | null>("serialPort", null);

// 获取 DOM 元素的引用（用于初始化图表）
const chartRef = ref<HTMLElement | null>(null);
// 存储 ECharts 实例
let chartInstance: echarts.ECharts | null = null;

// 系统电流数据，用于图表显示
const systemCurrentData = ref<{ time: string; value: number }[]>([]);
// 电堆电流数据，用于图表显示
const stackCurrentData = ref<{ time: string; value: number }[]>([]);
// 数据的最大点数，与index.vue保持一致
const MAX_DATA_POINTS = 300;

// 初始化图表的方法
const initChart = () => {
  if (chartRef.value) {
    // 初始化 echarts 实例
    chartInstance = echarts.init(chartRef.value);

    // 配置项
    const option = {
      title: {
        text: "电流实时曲线",
      },
      grid: {
        left: "3%",
        right: "4%",
        bottom: "15%", // 增加底部边距以容纳dataZoom滑块
        containLabel: true,
      },
      tooltip: {
        trigger: "axis",
        formatter: function (params: any) {
          let result = params[0].name + "<br/>";
          params.forEach((param: any) => {
            result +=
              param.marker + param.seriesName + ": " + param.value + "A<br/>";
          });
          return result;
        },
      },
      toolbox: {
        feature: {
          saveAsImage: {},
        },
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
        name: "电流(A)",
        // 初始时不设置固定范围，由updateChart动态计算
        interval: 1
      },
      series: [
        {
          name: "系统电流",
          type: "line",
          data: [],
          lineStyle: {
            color: "#36A2EB",
            width: 2,
          },
          itemStyle: {
            color: "#36A2EB", // 数据点颜色
            radius: 3,
          },
          smooth: false, // 直线
          animation: false, // 关闭动画，提高性能
        },
        {
          name: "电堆电流",
          type: "line",
          data: [],
          lineStyle: {
            color: "#FF6384",
            width: 2,
          },
          itemStyle: {
            color: "#FF6384", // 数据点颜色
            radius: 3,
          },
          smooth: false, // 直线
          animation: false, // 关闭动画，提高性能
        },
      ],
    };

    // 使用配置项渲染图表
    chartInstance.setOption(option);
  }
};

// 窗口大小变化时调整图表尺寸
const resizeChart = () => {
  chartInstance?.resize();
};

// 更新电流数据数组
const updateCurrentData = () => {
  if (!serialPort || !serialPort.deviceData?.value) {
    return;
  }

  // 获取当前时间，格式化为HH:MM:SS
  const now = new Date();
  const timeStr = now.toTimeString().slice(0, 8);

  // 从deviceData中获取系统电流和电堆电流值
  const deviceData = serialPort.deviceData.value;
  const systemCurrentItem = deviceData.find((item: any) => item.item === "系统电流");
  const stackCurrentItem = deviceData.find((item: any) => item.item === "电堆电流");

  // 转换为数值类型
  const systemCurrentValue = parseFloat(systemCurrentItem?.value || "0");
  const stackCurrentValue = parseFloat(stackCurrentItem?.value || "0");

  // 更新系统电流数据
  if (systemCurrentData.value.length >= MAX_DATA_POINTS) {
    systemCurrentData.value.shift(); // 移除最旧的数据点
  }
  systemCurrentData.value.push({
    time: timeStr,
    value: systemCurrentValue
  });

  // 更新电堆电流数据
  if (stackCurrentData.value.length >= MAX_DATA_POINTS) {
    stackCurrentData.value.shift(); // 移除最旧的数据点
  }
  stackCurrentData.value.push({
    time: timeStr,
    value: stackCurrentValue
  });

  // 更新图表
  updateChart();
};

// 更新图表数据
const updateChart = () => {
  if (!chartInstance) {
    return;
  }

  // 从电流数据中提取时间和值
  const timeData = systemCurrentData.value.map((item) => item.time);
  const systemCurrentValues = systemCurrentData.value.map((item) => item.value);
  const stackCurrentValues = stackCurrentData.value.map((item) => item.value);

  // 计算当前电流的最小值和最大值
  const allCurrentValues = [...systemCurrentValues, ...stackCurrentValues].filter(value => !isNaN(value));

  let yAxisMin = 0;
  let yAxisMax = 10;

  // 处理数据为空的情况
  if (allCurrentValues.length > 0) {
    const minCurrent = Math.min(...allCurrentValues);
    const maxCurrent = Math.max(...allCurrentValues);

    // 动态计算Y轴范围：最低值为当前最小值减3但不小于0，最高值为当前最大值加4
    yAxisMin = Math.max(0, minCurrent - 3);
    yAxisMax = maxCurrent + 4;
  }

  // 更新图表数据
  chartInstance.setOption({
    xAxis: {
      data: timeData,
    },
    yAxis: {
      min: yAxisMin,
      max: yAxisMax
    },
    series: [
      {
        data: systemCurrentValues,
      },
      {
        data: stackCurrentValues,
      },
    ],
  });
};

// 监听deviceData变化，实时更新电流曲线
if (serialPort && serialPort.deviceData) {
  watch(
    () => serialPort.deviceData.value,
    (newVal) => {
      if (newVal && newVal.length > 0) {
        updateCurrentData();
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
.mid-center-bottom {
  grid-area: mid-center-bottom;
}
</style>
