<template>
  <div class="top-left">
    <div class="company-info">
      <div class="company-logo">FQYTECH</div>
      <div class="company-name">风氢源科技</div>
    </div>
  </div>
</template>

<script setup lang="ts"></script>

<style lang="scss" scoped>
.top-left {
  grid-area: top-left;
  display: flex;
  align-items: center;
  padding: 0 20px;
}

.company-info {
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 5px;
}

.company-logo {
  font-size: 24px;
  font-weight: bold;
  color: #2577e3;
  letter-spacing: 1px;
  text-shadow: 1px 1px 2px rgba(0, 0, 0, 0.1);
}

.company-name {
  font-size: 18px;
  color: #333;
  font-weight: 500;
}
</style>
