<template>
  <div ref="chartRef" class="mid-center-top"></div>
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
  parseSerialResponse: (data: Uint8Array) => void;
}

// 从父组件注入串口功能和电压数据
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
        text: "电压实时曲线",
      },
      tooltip: {
        trigger: "axis",
        formatter: function (params: any) {
          let result = params[0].name + "<br/>";
          params.forEach((param: any) => {
            result +=
              param.marker + param.seriesName + ": " + param.value + "V<br/>";
          });
          return result;
        },
      },
      grid: {
        left: "3%",
        right: "4%",
        bottom: "15%", // 增加底部边距以容纳dataZoom滑块
        containLabel: true,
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
        name: "电压(V)",
        // 初始化时不设置固定范围，由updateChart动态计算
        interval: 0.5, // 设置Y轴刻度间隔为0.5，使显示更清晰
      },
      series: [
        {
          name: "系统电压",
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
          name: "电堆电压",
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

  // 从voltageData中提取时间和值
  const timeData = serialPort.voltageData?.value?.map((item: DataPoint) => item.time) || [];
  const voltageValues =
    serialPort.voltageData?.value?.map((item: DataPoint) => item.value) || [];
  const stackVoltageValues =
    serialPort.stackVoltageData?.value?.map((item: DataPoint) => item.value) || [];

  // 计算Y轴的动态最大值和最小值：系统电压和电堆电压中的最大值和最小值
  let maxVoltage = 0;
  let minVoltage = Infinity;

  // 获取系统电压的最大值和最小值
  if (voltageValues.length > 0) {
    const voltageMax = Math.max(...voltageValues);
    const voltageMin = Math.min(...voltageValues);
    maxVoltage = Math.max(maxVoltage, voltageMax);
    minVoltage = Math.min(minVoltage, voltageMin);
  }

  // 获取电堆电压的最大值和最小值
  if (stackVoltageValues.length > 0) {
    const stackVoltageMax = Math.max(...stackVoltageValues);
    const stackVoltageMin = Math.min(...stackVoltageValues);
    maxVoltage = Math.max(maxVoltage, stackVoltageMax);
    minVoltage = Math.min(minVoltage, stackVoltageMin);
  }

  // 动态调整Y轴范围：
  // 当有数据时，最小值为数据中的最小值-2，最大值为数据中的最大值+4
  // 当没有数据时，最小值为0，最大值为5（默认值）
  let yAxisMin = 0;
  let yAxisMax = 5;

  if (minVoltage !== Infinity) {
    yAxisMin = minVoltage - 2;
    yAxisMax = maxVoltage + 4;
  }

  // 动态设置Y轴步进值：大于40时步进为2，大于10时为1，否则为0.5
  const yAxisInterval = maxVoltage > 40 ? 2 : (maxVoltage > 10 ? 1 : 0.5);

  // 更新图表数据
  chartInstance.setOption({
    xAxis: {
      data: timeData,
    },
    yAxis: {
      max: yAxisMax, // 设置动态最大值
      min: yAxisMin, // 设置动态最小值
      interval: yAxisInterval, // 动态调整Y轴刻度间隔
    },
    series: [
      {
        data: voltageValues,
      },
      {
        data: stackVoltageValues,
      },
    ],
  });
};

// 监听电压数据变化，实时更新图表
if (serialPort) {
  // 监听系统电压数据变化
  if (serialPort.voltageData) {
    watch(
      () => serialPort.voltageData.value,
      (newVal) => {
        if (newVal && newVal.length > 0) {
          updateChart();
        }
      },
      { deep: true }
    );
  }

  // 监听电堆电压数据变化
  if (serialPort.stackVoltageData) {
    watch(
      () => serialPort.stackVoltageData.value,
      (newVal) => {
        if (newVal && newVal.length > 0) {
          updateChart();
        }
      },
      { deep: true }
    );
  }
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
.mid-center-top {
  grid-area: mid-center-top;
}
</style>
