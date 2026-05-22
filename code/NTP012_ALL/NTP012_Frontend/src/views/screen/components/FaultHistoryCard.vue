<template>
  <article class="panel-card fault-history-card">
    <div class="panel-head"><h2>故障/告警记录</h2><span>{{ items.length }} 项</span></div>
    <div class="fault-history-columns">
      <section>
        <h3>故障</h3>
        <div v-if="faultItems.length" class="fault-history-list">
          <span v-for="item in faultItems" :key="item.key" :class="item.level">
            <b>{{ item.levelText }}</b>
            <strong>{{ item.text }}</strong>
            <small>{{ item.time }}<em v-if="item.count > 1">×{{ item.count }}</em></small>
          </span>
        </div>
        <div v-else class="empty-note">暂无故障记录</div>
      </section>
      <section>
        <h3>告警</h3>
        <div v-if="warningItems.length" class="fault-history-list">
          <span v-for="item in warningItems" :key="item.key" :class="item.level">
            <b>{{ item.levelText }}</b>
            <strong>{{ item.text }}</strong>
            <small>{{ item.time }}<em v-if="item.count > 1">×{{ item.count }}</em></small>
          </span>
        </div>
        <div v-else class="empty-note">暂无告警记录</div>
      </section>
    </div>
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
  count: number;
};

const props = defineProps<{
  items: FaultHistoryItem[];
}>();

const faultItems = computed(() => props.items.filter((item) => item.level === "fault"));
const warningItems = computed(() => props.items.filter((item) => item.level === "warning"));
</script>
