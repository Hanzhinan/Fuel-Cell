<template>
  <div class="bottom">
    <div class="bottom-item">

    </div>

    <div class="bottom-item"></div>
  </div>
</template>

<script setup lang="ts">
// import Block from '../Block.vue';

</script>

<style lang="scss" scoped>
.bottom {
  grid-area: bottom;
  display: flex;
  gap: 10px;
  padding: 10px;
}

.bottom-item {
  flex: 1;
  // background-color: #f0f0f0;
  // border: 1px solid #ccc;
  display: flex;
  justify-content: center;
  align-items: center;
  border-radius: 4px;
}

.button-row {
  display: flex;
  gap: 20px;
}

.large-button {
  font-size: 20px;
  /* 默认字体大小约为14px，放大1倍 */
  padding: 15px 30px;
  /* 默认内边距约为10px 20px，放大1倍 */
  min-width: 120px;
  height: auto;
}
</style>
