<template>
  <article class="panel-card fault-history-card">
    <div class="panel-head"><h2>当前故障/告警时间树</h2><span>{{ sortedItems.length }} 项</span></div>
    <div v-if="sortedItems.length" class="fault-history-tree">
      <span v-for="item in sortedItems" :key="item.key" :class="item.level">
        <small>{{ item.time }}</small>
        <i aria-hidden="true"></i>
        <strong><b>{{ item.levelText }}</b>{{ item.text }}<em v-if="item.count > 1">×{{ item.count }}</em></strong>
      </span>
    </div>
    <div v-else class="empty-note fault-history-empty">暂无正在发生的故障/告警</div>
  </article>
</template>

<script setup lang="ts">
import { computed } from 'vue';

type FaultHistoryItem = {
  key: string;
  level: "fault" | "warning";
  levelText: string;
  text: string;
  time: string;
  timestampMs: number;
  count: number;
};

const props = defineProps<{
  items: FaultHistoryItem[];
}>();

const sortedItems = computed(() =>
  [...props.items].sort((a, b) => b.timestampMs - a.timestampMs),
);
</script>
