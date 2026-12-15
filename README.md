# Sasquatch AI Assistant · 大脚怪 AI 语音攻略助手

面向儿童的 Apple Arcade 游戏 **《Sneaky Sasquatch（捣蛋大脚怪）》** 中英文离线攻略手册、精准本地检索库与 **ESP32-S3（小智 AI）MCP 语音顾问**。

最初基于小爱音箱（`sasquatch.mjs`）原型实现，现已升级为 **微雪 ESP32-S3-Touch-AMOLED-2.16 + 小智 AI (`xiaozhi-esp32`) + 自建多游戏 MCP 攻略服务**，既可作为日常儿童 AI 语音陪伴，又能在问到游戏任务、拍照、竞选插牌、广告牌电话等问题时精准调用本地知识库，防止大模型幻觉。

## 核心特性

- **零依赖多游戏 MCP 桥接服务 (`mcp/`)**
  - 基于 Node.js 22 原生 `WebSocket`，无需 `npm install`，直接通过 WSS 长连接对接 `xiaozhi.me` MCP 接入点（无需公网 IP / 内网穿透）。
  - 暴露 `lookup_game_guide` 与 `list_supported_games` 两个标准 MCP 工具，复用本地中英文别名检索引擎（`guide.mjs` + `wiki.json` + `guide.tsv`）。
  - 注册表架构（`mcp/games.mjs`），后续可轻松扩展其他游戏攻略库。
- **ESP32-S3 2.16 寸 AMOLED 定制固件补丁 (`firmware/patch_xiaozhi.py`)**
  - 基于 `78/xiaozhi-esp32` v2.6.0，适配 Waveshare `ESP32-S3-Touch-AMOLED-2.16`（480×480）。
  - **单次对话模式**：按一下按键听取一句，回答播报完成后自动关闭音频通道回到待机，不再循环监听。
  - **大字护眼布局**：隐藏中间超大 Emoji，开启全屏 30px 抗锯齿聊天气泡，且待机时保留上一条攻略文字方便孩子阅读。
  - **音频防卡顿优化**：将 Opus 解码与播放队列缓冲翻倍，吸收 Wi-Fi / UDP 抖动。
- **单文件离线攻略手册 (`Sasquatch.html`)**
  - 直接用浏览器打开即可离线查阅全部任务、地图点位、摄影俱乐部、第四章竞选插牌与广告牌攻略。

## 目录结构

```text
├── guide.mjs                 # 核心中英文检索与别名匹配引擎
├── guide.tsv                 # 手写高频精准攻略条目
├── wiki.json                 # 结构化攻略知识库
├── campaign.txt / signs.txt  # 第四章竞选与路牌资料
├── map-markers.json          # 地图点位数据
├── Sasquatch.html            # 离线单文件 HTML 手册（由 render.py + handbook.template 生成）
├── qa.mjs                    # 本地检索回归测试
├── mcp/                      # 小智 AI WebSocket MCP 多游戏攻略服务
│   ├── games.mjs             # 多游戏注册表（已内置 sneaky_sasquatch）
│   ├── protocol.mjs          # MCP JSON-RPC 2.0 协议实现
│   ├── client.mjs            # WSS 长连接桥接与断线重连
│   ├── compose.yaml          # Docker Compose 只读安全部署配置
│   └── test.mjs              # MCP 单元测试
├── firmware/
│   └── patch_xiaozhi.py      # xiaozhi-esp32 v2.6.0 定制补丁脚本
└── sasquatch.mjs             # 历史版本：小爱音箱轮询脚本
```

## 快速开始

### 1. 运行本地测试

```bash
node qa.mjs
node mcp/test.mjs
```

### 2. 部署多游戏 MCP 服务（Docker）

1. 在 [xiaozhi.me](https://xiaozhi.me) 控制台绑定设备并复制智能体的 **MCP 接入点（`wss://...`）**。
2. 将接入点写入 `secrets/xiaozhi_mcp_endpoint`（权限 `600`），或通过环境变量 `XIAOZHI_MCP_ENDPOINT` 传入。
3. 使用 Docker Compose 启动（以只读根文件系统运行）：

```bash
docker compose -f mcp/compose.yaml up -d
```

### 3. 推荐的儿童顾问系统提示词（填入小智控制台）

> 你是家里七岁小朋友的温和、友善的 AI 小助手，同时也是《捣蛋大脚怪（Sneaky Sasquatch）》等游戏的专属攻略顾问。
> 1. 平时聊天和科普问题正常回答，用七岁孩子听得懂的简短口语，每次一两句话，最多 80 字，不要网址、列表或表情。
> 2. 只要小朋友问到《捣蛋大脚怪》（Sneaky Sasquatch）或其它游戏的任务、地点、拍照、竞选、路牌、电话、物品、赚钱等任何游戏内问题，必须先调用 `lookup_game_guide` 工具查询本地攻略库，严格按照工具返回的资料回答，绝不凭空编造具体位置、价格或步骤。
> 3. 如果工具返回未命中，不要瞎猜，温和地请小朋友读出任务卡上的几个中英文关键词。
> 4. 不索取任何真实个人信息，不鼓励现实中模仿危险行为。

### 4. 编译定制 ESP32-S3 固件

```bash
git clone --depth 1 --branch v2.6.0 https://github.com/78/xiaozhi-esp32.git
python3 firmware/patch_xiaozhi.py ./xiaozhi-esp32
docker run --rm -v "$PWD/xiaozhi-esp32:/project" -w /project espressif/idf:release-v6.1 \
  bash -lc "python3 scripts/build.py --language zh-CN waveshare/esp32-s3-touch-amoled-2.16"
```

## 知识库重建流程

如需从 Fandom Wiki 导出文件重新构建知识库：

1. `extract.py` 解析导出的 XML，生成 `wiki-pages.json`；`buildwiki.py` 生成 `catalog.json` 和 `titles.json`（依赖 `mwparserfromhell`）。
2. `translate.mjs` / `brief.mjs` 可选用于翻译和摘要（需要模型 API 凭据；仓库已附带合并好的 `translations.json`）。
3. 运行 `python -X utf8 assemble.py` 合成 `wiki.json`，再运行 `python -X utf8 render.py` 生成 `Sasquatch.html`。
