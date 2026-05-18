<template>
  <article class="panel-card">
    <div class="panel-head"><h2>错误码映射</h2></div>
    <div class="mapping-list">
      <span v-for="(row, index) in rows" :key="row[0]" :class="{ 'with-divider': index === 1 || index === 3 }">
        <b>{{ row[0] }}</b>
        <strong :class="{ 'danger-text': index < 4 || (row[0] === 'DCDC故障码' && hasActiveDcdcFault) }">{{ row[1] }}</strong>
      </span>
    </div>
  </article>
</template>

<script setup lang="ts">
defineProps<{
  rows: string[][];
  hasActiveDcdcFault: boolean;
}>();
</script>
