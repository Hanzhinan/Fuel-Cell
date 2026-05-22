<template>
  <article class="panel-card">
    <div class="panel-head"><h2>告警列表</h2></div>
    <div v-if="alerts.length" class="alert-list">
      <div v-for="item in alerts" :key="item.level + item.text + item.time" :class="['alert-row', item.level]">
        <b>{{ item.levelText }}</b><span>{{ item.text }}</span><time>{{ item.time }}</time>
      </div>
    </div>
    <div v-else class="empty-note">暂无告警数据</div>
  </article>
</template>

<script setup lang="ts">
import type { AlertItem } from '../../../api/types';

defineProps<{ alerts: AlertItem[] }>();
</script>
