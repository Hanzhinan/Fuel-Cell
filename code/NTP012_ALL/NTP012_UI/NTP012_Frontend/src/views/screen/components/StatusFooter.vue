<template>
  <div class="status-footer">
    <span>通信状态：<b>{{ serialStatusText }}</b></span>
    <span>协议：{{ protocol.toUpperCase() }} RTU</span>
    <span>设备ID：{{ deviceRuntimeIdText }}</span>
    <span>波特率：{{ baudRate }}</span>
    <span>硬件版本：HW {{ hardwareVersionDisplayText }}</span>
    <span>软件版本：SW {{ softwareVersionDisplayText }}</span>
    <span>数据刷新：{{ pollInterval.toFixed(1) }}s</span>
  </div>
</template>

<script setup lang="ts">
defineProps<{
  serialStatusText: string;
  protocol: string;
  deviceRuntimeIdText: string;
  baudRate: string;
  hardwareVersionDisplayText: string;
  softwareVersionDisplayText: string;
  pollInterval: number;
}>();
</script>
