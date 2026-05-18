<template>
  <header class="topbar">
    <div class="brand-block">
      <svg class="h2-logo" viewBox="0 0 56 64" role="img" aria-label="H2 logo">
        <path d="M28 2 52 16v32L28 62 4 48V16L28 2Z" />
        <text class="logo-h" x="17" y="33">H</text>
        <text class="logo-2" x="33" y="45">2</text>
      </svg>
      <div>
        <div class="brand-row"><strong>风氢源科技</strong><span></span><b>氢燃料电池控制系统</b></div>
        <p>安全 · 高效 · 智能 · 可靠</p>
      </div>
    </div>
    <div class="top-actions">
      <span :class="['status-pill', topSerialStatusClass]"><i></i>{{ topSerialStatusText }}</span>
      <span class="status-pill">{{ topRefreshStatusText }}</span>
      <span class="status-pill">{{ topClockText }}</span>
      <label class="search-box"><span>搜索</span><input placeholder="参数 / 告警 / 功能" /></label>
      <button class="icon-button" type="button">告警 {{ topAlertCount }}</button>
      <button class="user-button" type="button">管理员</button>
    </div>
  </header>
</template>

<script setup lang="ts">
defineProps<{
  topSerialStatusClass: string;
  topSerialStatusText: string;
  topRefreshStatusText: string;
  topClockText: string;
  topAlertCount: number;
}>();
</script>
