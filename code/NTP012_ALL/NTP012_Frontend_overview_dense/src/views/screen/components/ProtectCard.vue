<template>
  <article class="panel-card protect-card">
    <div class="panel-head"><h2>保护/故障</h2></div>
    <div class="protect-grid">
      <span v-for="row in rows" :key="row[0]"><b>{{ row[0] }}</b><strong>{{ row[1] }}</strong></span>
    </div>
  </article>
</template>

<script setup lang="ts">
defineProps<{ rows: string[][] }>();
</script>
