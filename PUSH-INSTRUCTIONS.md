# 发布操作步骤（手把手）

## 0. 前置
本目录（publish/github-upload）已经是一个干净的 git 仓库（1 个提交：
"Xiaomi Redmi 9T (lime / SM6115) mainline Linux progress ..."），直接推即可。

## 1. 推 GitHub（3 分钟）
1. 在 GitHub 网页新建空仓库，例如 `lime-mainline`（不要勾选 README/LICENSE）。
2. 在本机执行：
   ```
   cd /root/dsh/lime-port/publish/github-upload
   git branch -M main
   git remote add origin https://github.com/<你的用户名>/lime-mainline.git
   git push -u origin main
   ```
   如果配置了 SSH key，可换成 `git@github.com:<用户名>/lime-mainline.git`。
3. 仓库地址填进 ISSUE/WIKI/MR 模板里的 `https://github.com/HJD-Dev365/lime-mainline`。

## 2. 给 99degree/linux 提 issue（触摸大佬，最重要）
1. 打开 https://github.com/99degree/linux/issues/new
2. 标题用：`NT36672A (host-download, hw_crc=1) — firmware download fails on Xiaomi lime (SM6115)`
3. 正文粘贴 `ISSUE-99degree.md`，把 `https://github.com/HJD-Dev365/lime-mainline` 换成你的仓库地址。
4. 提完后把 issue 链接发我，我可以根据回复继续分析。

## 3. Nura pmaports MR（等 Nura GitLab 账号注册好）
1. 注册：https://gitlab.nura.eco （如果没有账号）
2. Fork `nura/pmaports`（或直接申请开发者权限）。
3. 本机 pmaports 仓库（/root/dsh/lime-port/pmaports）已经有完整分支：
   ```
   cd /root/dsh/lime-port/pmaports
   git remote add fork https://gitlab.nura.eco/<你的用户名>/pmaports.git
   git push fork lime-port
   ```
4. 在 GitLab 打开 MR：源分支 `<你的用户名>:lime-port` → 目标 `nura/pmaports:main`
5. 描述粘贴 `NURA-MR.md`，按提示补链接。

## 4. Nura wiki 更新（最简单，效果很好）
1. 登录 https://wiki.nura.eco （注册账号）
2. 打开 https://wiki.nura.eco/wiki/Xiaomi_Redmi_9T_(xiaomi-lime)
3. 编辑，按 `WIKI-UPDATE.md` 补充内容（状态表改成 Nura 可运行、屏幕/SSH 可用等）。
4. 保存即可（页面作者 Heit0r 会看到）。

## 5. 需要我做的
发布后把仓库/issue/MR 链接发我，我可以：
- 跟进大佬回复，继续定位触摸问题；
- 整理下一轮补丁（触摸驱动、WiFi）；
- 更新 wiki/文档。
