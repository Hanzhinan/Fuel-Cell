<template>
  <article class="panel-card comm-status-card">
    <div class="panel-head"><h2>通信状态</h2></div>
    <div>
      <p class="muted-line">{{ channel }}</p>
      <div class="quality-grid">
        <span v-for="row in rows" :key="row[0]">{{ row[0] }}<strong>{{ row[1] }}</strong></span>
      </div>
    </div>
  </article>
</template>

<script setup lang="ts">
defineProps<{
  channel: string;
  rows: string[][];
}>();
</script>
