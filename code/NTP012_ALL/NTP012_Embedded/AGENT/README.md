# AGENT Workspace

本目录用于沉淀各线程的工作结果，避免线程关闭后上下文丢失。

## 使用规则
- 每个工作线程单独使用一个子目录。
- 每个线程至少维护：
  - `summary.md`
  - `risks.md`
- 每日总结线程单独维护：
  - `daily_summary/summary.md`
  - `daily_summary/risks.md`

## 建议目录
- `thread_reports/`
- `thread_reports/daily_summary/`
- `thread_reports/code_worker/`

## 输出原则
- 先写结论，再写细节。
- 风险必须单独写入 `risks.md`。
- 每日总结只汇总各线程已有结论，不重复通读大体量原始资料。
