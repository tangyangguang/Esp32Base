# 应用接入与版本适配

本文给出业务项目接入当前 `Esp32Base` 的最短正确路径，以及使用旧 Profile 或旧 OTA 接口的项目一次性适配方法。当前版本只维护一套最终契约，不提供旧宏、旧 API 或旧协议兼容层。

## 重要：统一引用基础库

业务项目强烈建议遵守以下方式：

- 使用 `symlink://` 引用独立、唯一的 Esp32Base Git 工作区；不要在业务仓库内复制源码、维护 `third_party/Esp32Base`、Git submodule 或私有修改版。
- 更新或适配业务项目时，先把统一 Esp32Base 工作区更新到当前最新提交；业务需要的共用能力应在本库实现、验证并提交，不在业务项目中分叉实现。
- 每次正式构建或发布由业务项目在自己的构建或验收记录中写明实际使用的 Esp32Base Git 提交。基础库工作区存在未提交修改时，应明确记录该构建不可由提交号完整复现。
- 复现历史构建时，根据记录临时检出对应 Esp32Base 提交；复现结束后恢复当前版本，不为历史构建保留源码副本。

本仓库只提供接入规范和[已知使用项目清单](../CONSUMERS.md)；具体引用方式、版本记录和升级时机由各业务项目负责。

## 1. 新项目接入顺序

1. 根据产品是否需要网络、本地维护面和 MQTT，选择一个 Profile。
2. 按硬件和业务需要显式开启 RTC、RS485、Record Store、Conditions、App Config 等正交能力。
3. 选择与芯片和 Flash 容量匹配的仓库分区表。
4. 在 `Esp32Base::begin()` 前完成硬件安全态、Web 默认认证、RTC 总线和业务 Web/API 注册。
5. 检查 `Esp32Base::begin()` 返回值；正常循环持续调用 `Esp32Base::handle()`。
6. 先通过主机测试和目标板构建，再做串口启动、Web、HTTP OTA、断网和真实执行器验证。

### Profile 选择

| 产品需要 | Profile |
| --- | --- |
| 仅核心日志、配置和系统信息 | `ESP32BASE_PROFILE_MINIMAL` |
| 无网络，但需要 Watchdog、Health、LittleFS 和文件日志 | `ESP32BASE_PROFILE_OFFLINE` |
| 需要 WiFi、配网、NTP、mDNS、认证 Web 和 HTTP Web OTA | `ESP32BASE_PROFILE_LOCAL` |
| 在 LOCAL 基础上还需要 MQTT/MQTTS | `ESP32BASE_PROFILE_IOT` |

RTC、Bus、Sleep、RS485、Record Store、Conditions和App Config 不随 Profile 自动开启。不要为了一个正交能力选择更重的 Profile，也不要创建新的组合 Profile。

## 2. PlatformIO 最小模板

以下模板适用于同级目录中的本地 `Esp32Base` 仓库；使用其它目录时只调整路径。

```ini
[env:product]
platform = platformio/espressif32@6.7.0
board = esp32dev
framework = arduino
board_build.partitions = ../../Esp32Base/partitions/esp32-4mb-ota-balanced.csv
lib_deps =
  Preferences
  WiFi
  DNSServer
  ESPmDNS
  LittleFS
  WebServer
  Update
  ESP32 Async UDP
  FS
  symlink://../../Esp32Base
build_flags =
  -D ESP32BASE_PROFILE=ESP32BASE_PROFILE_LOCAL
  -D ESP32BASE_DEFAULT_HOSTNAME=\"product-device\"
```

上面的名称都指 Arduino ESP32 framework 自带库，不要添加 Registry 作者、版本约束或同名第三方包。使用 Arduino Core 3.x 时，在对应 env 追加 Core 3 新拆分出的两个内置库：

```ini
[env:product_arduino3]
extends = env:product
lib_deps =
  ${env:product.lib_deps}
  Networking
  Hash
```

`MINIMAL`、`OFFLINE` 和特殊裁剪组合应参考 `examples/profile_baseline/platformio.ini` 显式列出实际 Arduino 内置依赖，避免 PlatformIO LDF 因示例源码或全局包状态意外带入 WiFi/Web。`Preferences` 是所有 Profile 的核心依赖；启用 FS 时增加 `LittleFS` 和 `FS`；启用 RTC 时增加 `Wire`。LOCAL/IOT 还需要上面模板中的网络、Web、OTA、AsyncUDP依赖，Core 3.x再增加`Networking`和`Hash`。不要在业务源码中为LDF添加无业务语义的framework占位include。

Esp32Base 的 `library.json` 只为库自身私有实现提供framework头文件搜索路径；应用的 `lib_deps` 仍负责让PlatformIO编译和链接对应内置库。ESP32-S3 与 ESP32-C3 应改用对应 board 和 `partitions/` 中对应分区表。

典型本地控制器可继续增加：

```ini
build_flags =
  -D ESP32BASE_PROFILE=ESP32BASE_PROFILE_LOCAL
  -D ESP32BASE_ENABLE_RTC=1
  -D ESP32BASE_RTC_DRIVER=ESP32BASE_RTC_DRIVER_DS3231
  -D ESP32BASE_ENABLE_RECORD_STORE=1
  -D ESP32BASE_ENABLE_CONDITIONS=1
  -D ESP32BASE_ENABLE_APP_CONFIG=1
  -D ESP32BASE_APP_CONFIG_MAX_GROUPS=3
  -D ESP32BASE_APP_CONFIG_MAX_FIELDS=12
```

容量宏必须按实际注册数量核算，不能依赖多余默认槽位。

## 3. 初始化骨架

```cpp
#include <Esp32Base.h>
#include <Wire.h>

void setup() {
    // 第一项先把执行器置于安全态。
    initializeOutputsOff();

#if ESP32BASE_ENABLE_RTC
    Wire.begin();
    Esp32BaseRtc::configure(Wire);
#endif

#if ESP32BASE_ENABLE_WEB
    Esp32BaseWeb::setDefaultAuth(PRODUCT_WEB_USER, PRODUCT_WEB_PASSWORD);
    registerBusinessWebRoutes();
#endif

    Esp32Base::setFirmwareInfo("product", "1.0.0");
    if (!Esp32Base::begin()) {
        enterSafeDiagnosticState();
        return;
    }

    initializeBusinessStorageAndState();
}

void loop() {
    handleBusinessStateMachine();
    Esp32Base::handle();
}
```

业务不得假定 `begin()` 一定成功。Web handler、MQTT callback 和文件操作应保持有界、非阻塞；泵、阀、电机、门锁等执行器的安全态和业务状态机仍由应用负责。

## 4. Web 与认证

启用 Web 的正式固件必须满足以下之一：

- `begin()` 前调用 `Esp32BaseWeb::setDefaultAuth(user, password)`；
- 设备 NVS 中已经存在有效 `eb_web` 认证。

两者都不存在时 Web fail-closed。不要启用 `ESP32BASE_WEB_ALLOW_INSECURE_DEFAULT_AUTH` 作为量产默认值，也不要记录、回显或提交真实密码。

业务首页、路由、POST 同源与认证检查、静态资源、App Config 和 System 维护边界见 `docs/04_web.md`；页面样式和 helper 见 `docs/11_web_ui_baseline.md`。

## 5. HTTP Web OTA

当前只存在 HTTP Web OTA：

- 浏览器 multipart：`/esp32base/ota`；
- PlatformIO raw binary：`/esp32base/ota/raw`，通过 `pio run -t webota` 调用。

应用的 `platformio.ini`：

```ini
extra_scripts =
  post:../../Esp32Base/scripts/esp32base_webota.py
```

设备地址和 Web Auth 放在 Git 忽略的本地配置中：

```ini
custom_esp32base_webota_host = product-device.local
custom_esp32base_webota_user = <current-web-auth-user>
custom_esp32base_webota_password = <current-web-auth-password>
```

不要配置 `upload_protocol = espota`，不要依赖 UDP 发现或 3232 端口。量产回滚、自检和 `ESP32BASE_OTA_REQUIRE_MARK_VALID` 见 `docs/05_ota.md`。

## 6. 旧应用一次性适配

### 旧 Profile 对应关系

旧 Profile 不再定义。以下表格用于修改业务构建配置，不表示库中保留兼容关系。

| 旧选择 | 当前等价起点 | 为保持旧能力还需显式开启 |
| --- | --- | --- |
| `CORE` | `MINIMAL` | 无 |
| `RUNTIME` | `OFFLINE` | `ESP32BASE_ENABLE_BUS=1`、`ESP32BASE_ENABLE_SLEEP=1` |
| `NET` | `MINIMAL` | WiFi、DNS、NTP、mDNS |
| `NET_RUNTIME` | `OFFLINE` | Bus、Sleep、WiFi、DNS、NTP、mDNS |
| `WEB` | `MINIMAL` | Bus、WiFi、DNS、NTP、mDNS、Web |
| `WEB_RUNTIME` | `OFFLINE` | Bus、Sleep、WiFi、DNS、NTP、mDNS、Web |
| `FULL` | `LOCAL` | 如果业务使用过 Bus 或 Sleep，分别显式开启 |

不要只机械替换名称：先检查应用是否实际使用 Bus、Sleep、Web、OTA、MQTT、RTC 和存储，再保留真实需要的能力。需要 MQTT 的最终产品直接选择 `IOT`，不要使用 `LOCAL + MQTT` 作为常规配置。

### 必须删除或替换的旧契约

| 旧内容 | 当前处理 |
| --- | --- |
| `ESP32BASE_ENABLE_WEB_OTA` | 删除；`ESP32BASE_ENABLE_OTA` 统一控制 HTTP Web OTA |
| `ESP32BASE_ENABLE_ARDUINO_OTA` | 删除 |
| `ArduinoOTA` include、依赖、回调和密码同步 | 删除 |
| `upload_protocol = espota`、端口3232配置 | 改用 `esp32base_webota.py` 和 Web Auth |
| `Esp32BaseOta::beginNetworkServices()` | 删除调用；网络服务由 `Esp32Base::begin()` 管理 |
| `Esp32BaseWeb::authUser()` / `authPassword()` | 删除调用；明文认证不再提供读取 API |

编译器会对旧 Profile、旧 OTA 宏、非法能力依赖和关闭核心能力给出明确错误。不要在业务仓库重新定义同名宏或增加兼容头文件绕过这些错误。

### 配置与数据

本次重构没有改变 `Esp32BaseConfig`、WiFi、Web Auth、hostname 和 App Config 的现有存储含义。只要业务自身配置结构和 key 未改变，重新编译、串口烧录或 OTA 后应继续保留已有有效配置，默认值不得覆盖用户值。

Record Store 容器现为格式 2，增加持久存储世代、保留策略和释放检查点；旧格式 1 会报告 `HeaderInvalid`，不会自动迁移、格式化或覆盖。已有记录需要保留时，升级前由应用安排导出；清理旧数据必须是明确确认的维护动作。`storeVersion` 仍是应用 payload 版本，不能靠修改它绕过容器格式检查。详见 [Record Store](12_record_store.md)。

如果业务同时修改了自己的 blob、文件或 Record Store 结构，则按业务当前规则处理；基础库不会猜测或迁移不透明业务数据。结构不兼容时应保持执行器安全关闭，并明确提示重新配置或执行经确认的维护动作。

## 7. 适配验收清单

现有项目修改后至少确认：

- 全仓不存在旧 Profile、旧 OTA 宏、`ArduinoOTA`、`espota` 和 3232 监听配置；
- Profile 默认能力与所有显式 `ESP32BASE_ENABLE_*` 相符；
- 正交硬件能力没有因 Profile 收敛而意外丢失；
- Web 默认认证在 `begin()` 前设置，正式构建不存在不安全默认认证；
- `Esp32Base::begin()` 失败时业务保持安全停机；
- `Esp32Base::handle()` 在正常循环持续执行；
- 分区表、最终 `firmware.bin` 和下一 OTA slot 余量满足产品门槛；
- 原有有效 NVS/LittleFS 配置在不清存储的升级后仍生效；
- 串口启动日志、WiFi/配网、Web、HTTP OTA、断网运行和恢复符合预期；
- IOT 项目额外验证 MQTTS 时间门禁、CA、重连、QoS、LWT、heap 峰值和长稳。

基础库自身的完整发布矩阵见 `docs/09_release_checklist.md`。业务项目必须在自己的 README 中记录实际命令、资源结果和尚未完成的实机验证，不能把基础库构建成功等同于产品验收完成。

## 示例依赖定位

本库示例通过 `lib_deps` 中的 `symlink://../..` 明确引用仓库根目录，并按 Profile 列出 Arduino 内置依赖。不要同时把整个仓库加入 `lib_extra_dirs`，否则 `.cache`、裸 `src` 等子目录可能成为额外候选库。LOCAL/IOT 需列出 Preferences、FS、WiFi、DNSServer、ESPmDNS、LittleFS、WebServer、Update 等实际依赖；Core 3 网络示例还显式列出 Networking、Hash。以对应示例当前 `platformio.ini` 为准，不把全部网络依赖带入 MINIMAL/OFFLINE。

登记到 Storage 的保护模式 Store 现在在受控 OTA、正常重启/deep sleep 前自动尝试提交已推进的释放检查点；失败保留错误但允许维护继续。应用仍需按批量执行普通检查点并支持幂等重放，不应在网络停止通知中执行 Flash 写入。记录示例现使用保护策略，旧默认轮转示例存储会报定义不匹配，按本页已有数据处理规则执行。

## Web 文件维护

需要从网页浏览、上传、下载、删除文件或格式化 LittleFS 的应用，在构建配置中显式设置 `ESP32BASE_ENABLE_WEB_FS=1`。Web 格式化成功回调随该入口触发。FileLog、应用文件 API、RecordStore 和 OTA 使用各自的能力开关。
